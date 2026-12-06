cmake_minimum_required(VERSION 3.25)

project(w2pp VERSION 1.0.0 LANGUAGES C CXX)

# One version source for the binaries, the release archive name and the
# packaged version file. The generated header lives in the build tree so the
# source tree stays free of generated files.
set(W2PP_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/Code/Version.h.in
  ${W2PP_GENERATED_INCLUDE_DIR}/Version.h
  @ONLY)

add_library(w2pp_version INTERFACE)
target_include_directories(w2pp_version INTERFACE ${W2PP_GENERATED_INCLUDE_DIR})

# Supported targets: Windows x64 and Linux x86_64. The on-disk and on-wire
# layouts are pinned to the historical Win32 x86 ABI, so the compiler target is
# verified rather than the pointer width alone: an ARM or ARM64 toolchain would
# otherwise pass a pointer-width-only gate and silently produce records the
# closed-source client cannot read. 32-bit x86 toolchains are no longer
# supported and fail configure like any other unsupported architecture.
if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR
    "w2pp supports Windows x64 and Linux x86_64 only; ${CMAKE_SYSTEM_NAME} is "
    "not supported. Configure on Windows with "
    "`cmake --preset windows-x64-debug`/`windows-x64-release` or on Linux with "
    "`cmake --preset linux-x64-debug`/`linux-x64-release`.")
endif()

include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "${CMAKE_CXX_FLAGS}")
set(CMAKE_REQUIRED_QUIET ON)

if(WIN32)
  # MSVC and clang-cl expose the compiler target through _M_X64 (and
  # _M_IX86/_M_ARM/_M_ARM64 for the architectures w2pp does not support).
  check_cxx_source_compiles([[
    #if !defined(_M_X64)
    #error not a Windows x64 target
    #endif
    static_assert(sizeof(void *) == 8, "Windows x64 requires 64-bit pointers");
    int main() { return 0; }
  ]] W2PP_TARGET_WINDOWS_X64)

  if(W2PP_TARGET_WINDOWS_X64)
    set(W2PP_TARGET_ARCH "windows-x64")
  else()
    check_cxx_source_compiles([[
      #if !defined(_M_IX86)
      #error not a 32-bit x86 target
      #endif
      int main() { return 0; }
    ]] W2PP_TARGET_WIN32_X86)
    if(W2PP_TARGET_WIN32_X86)
      message(FATAL_ERROR
        "w2pp no longer supports Windows x86 (Win32). Configure with "
        "`cmake --preset windows-x64-debug` or "
        "`cmake --preset windows-x64-release`.")
    endif()

    check_cxx_source_compiles([[
      #if !defined(_M_ARM) && !defined(_M_ARM64)
      #error not an ARM target
      #endif
      int main() { return 0; }
    ]] W2PP_TARGET_WINDOWS_ARM)
    if(W2PP_TARGET_WINDOWS_ARM)
      message(FATAL_ERROR
        "w2pp does not support Windows on ARM. Configure with "
        "`cmake --preset windows-x64-debug` or "
        "`cmake --preset windows-x64-release`.")
    endif()
    message(FATAL_ERROR
      "w2pp supports Windows x64 only; this toolchain targets an unsupported "
      "architecture. Configure with `cmake --preset windows-x64-debug` or "
      "`cmake --preset windows-x64-release`.")
  endif()
else()
  # Linux: GCC/Clang expose the target through __x86_64__, and the pointer
  # width has to agree with the detected architecture so a mixed toolchain
  # fails instead of producing a binary with the wrong layout.
  check_cxx_source_compiles([[
    #if !defined(__x86_64__)
    #error not an x86_64 target
    #endif
    static_assert(sizeof(void *) == 8, "Linux x86_64 requires 64-bit pointers");
    int main() { return 0; }
  ]] W2PP_TARGET_LINUX_X86_64)

  if(W2PP_TARGET_LINUX_X86_64)
    set(W2PP_TARGET_ARCH "linux-x64")
  else()
    check_cxx_source_compiles([[
      #if !defined(__i386__)
      #error not an i386 target
      #endif
      int main() { return 0; }
    ]] W2PP_TARGET_LINUX_I386)
    if(W2PP_TARGET_LINUX_I386)
      message(FATAL_ERROR
        "w2pp no longer supports Linux i386. Configure with "
        "`cmake --preset linux-x64-debug` or `cmake --preset linux-x64-release`.")
    endif()

    check_cxx_source_compiles([[
      #if !defined(__arm__) && !defined(__aarch64__)
      #error not an ARM target
      #endif
      int main() { return 0; }
    ]] W2PP_TARGET_LINUX_ARM)
    if(W2PP_TARGET_LINUX_ARM)
      message(FATAL_ERROR
        "w2pp does not support Linux on ARM. Configure with "
        "`cmake --preset linux-x64-debug` or `cmake --preset linux-x64-release`.")
    endif()
    message(FATAL_ERROR
      "w2pp supports Linux x86_64 only; this toolchain targets an unsupported "
      "architecture. Configure with `cmake --preset linux-x64-debug` or "
      "`cmake --preset linux-x64-release`.")
  endif()
endif()

message(STATUS "w2pp target architecture: ${W2PP_TARGET_ARCH}")

# Linux x86_64 already aligns long long/double to 8 bytes and uses a 64-bit
# time_t, which is what the persisted records expect. Keep both assertions so a
# toolchain that changes either fails configure instead of writing records with
# a different layout.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  check_cxx_source_compiles("
    #include <time.h>
    static_assert(sizeof(void *) == 8, \"w2pp requires 64-bit pointers\");
    static_assert(sizeof(time_t) == 8, \"w2pp requires a 64-bit time_t\");
    int main() { return 0; }
  " W2PP_LINUX_X86_64_ABI)

  if(NOT W2PP_LINUX_X86_64_ABI)
    message(FATAL_ERROR
      "The Linux build requires a 64-bit x86_64 toolchain with 64-bit "
      "time_t. Reconfigure with `cmake --preset linux-x64-debug` or "
      "`cmake --preset linux-x64-release`.")
  endif()
endif()

# Windows-specific toolchain settings. Linux keeps its system C++ runtime and
# must not receive MSVC options or the Win32 preprocessor environment.
if(WIN32)
  # Match the legacy ABI: Debug uses the debug CRT, Release uses the release CRT.
  # This also fixes the old Release project that linked a debug CRT.
  if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

    # Legacy sources are ANSI/CP949 and produce many warnings; keep the legacy
    # warning level and disable the CRT deprecation warnings during migration.
    # Legacy sources predate strict conformance (e.g. `goto` over an
    # initialization); keep the permissive mode the old vcxproj build used.
    add_compile_options(/W3 /permissive /Zc:strictStrings-)
  endif()

  # WIN32_LEAN_AND_MEAN keeps <Windows.h> from pulling in the old Winsock.h so
  # asio can include Winsock2.
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS _MBCS WIN32 _WINDOWS _WIN32_WINNT=0x0601 WIN32_LEAN_AND_MEAN _WINSOCK_DEPRECATED_NO_WARNINGS)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
find_package(asio CONFIG REQUIRED)
find_package(tomlplusplus CONFIG REQUIRED)

# PostgreSQL client library for the DBSrv storage layer. vcpkg ships the
# find_package integration; requiring it here makes a missing or unsupported
# triplet fail configure instead of producing a DBSrv without a store.
find_package(PostgreSQL REQUIRED)

# Small executable that only prints the linked libpq version. It proves the
# manifest resolves and links the client library on every supported triplet.
add_executable(libpq_probe tests/tools/libpq_probe.cpp)
target_link_libraries(libpq_probe PRIVATE PostgreSQL::PostgreSQL)

# Smoke executable for the vendored BCrypt target (hash + verify).
add_executable(bcrypt_probe tests/tools/bcrypt_probe.cpp)
target_link_libraries(bcrypt_probe PRIVATE w2pp_bcrypt)

# Portable asio settings. ASIO_USE_TS_EXECUTOR_AS_DEFAULT works around asio
# 1.38's default any_io_executor constraints failing under MSVC 19.44/C++20.
add_compile_definitions(ASIO_STANDALONE ASIO_USE_TS_EXECUTOR_AS_DEFAULT)
add_compile_definitions($<$<CONFIG:Debug>:_PACKET_DEBUG>)

# No transitional Win32 libraries: the servers and the shared code no longer
# call user32, gdi32 or winmm. Winsock is linked by the asio headers.

# ---------------------------------------------------------------------------
# BCrypt (vendored): password and secure-token hashing for DBSrv.
# ---------------------------------------------------------------------------

add_library(w2pp_bcrypt STATIC
  third_party/bcrypt/bcrypt.c
  third_party/bcrypt/blowfish.c
  third_party/bcrypt/w2pp_bcrypt.c
  third_party/bcrypt/w2pp_bcrypt_random.cpp
  third_party/bcrypt/w2pp_bcrypt.h
  third_party/bcrypt/blf.h
)

target_include_directories(w2pp_bcrypt PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/bcrypt
)

# ---------------------------------------------------------------------------
# Storage: PostgreSQL persistence, record codec and credential security.
# ---------------------------------------------------------------------------

add_library(w2pp_storage STATIC
  Code/storage/StorageConfig.cpp
  Code/storage/StorageConfig.h
  Code/storage/Database.cpp
  Code/storage/Database.h
  Code/storage/Schema.cpp
  Code/storage/Schema.h
  Code/storage/RecordCodec.cpp
  Code/storage/RecordCodec.h
  Code/storage/Records.h
  Code/storage/AccountRepository.cpp
  Code/storage/AccountRepository.h
  Code/storage/GuildRepository.cpp
  Code/storage/GuildRepository.h
  Code/storage/GuildStateLegacy.cpp
  Code/storage/GuildStateLegacy.h
  Code/storage/GuildStateImporter.cpp
  Code/storage/GuildStateImporter.h
  Code/storage/LegacyImporter.cpp
  Code/storage/LegacyImporter.h
  Code/security/PasswordHash.cpp
  Code/security/PasswordHash.h
  Code/security/CredentialBytes.cpp
  Code/security/CredentialBytes.h
)

target_include_directories(w2pp_storage PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/Code
)

target_link_libraries(w2pp_storage PUBLIC PostgreSQL::PostgreSQL w2pp_bcrypt)

# ---------------------------------------------------------------------------
# Legacy importer CLI
# ---------------------------------------------------------------------------

add_executable(dbimport
  Code/tools/dbimport.cpp
)

target_link_libraries(dbimport PRIVATE w2pp_storage w2pp_core)

# ---------------------------------------------------------------------------
# TOML parser: header-only toml++ with the project ABI.
#
# Parsing stays header-only (TOML_HEADER_ONLY=1) as a project invariant: the
# parser and its callers share one set of compiler flags and therefore one ABI,
# so a vcpkg-built static library can never disagree with the project targets
# over toml++'s own value/table layouts. Do not link tomlplusplus::tomlplusplus:
# its INTERFACE options force -DTOML_HEADER_ONLY=0.
# ---------------------------------------------------------------------------

add_library(w2pp_toml INTERFACE)

get_target_property(W2PP_TOML_INCLUDE_DIRS tomlplusplus::tomlplusplus
  INTERFACE_INCLUDE_DIRECTORIES)
target_include_directories(w2pp_toml SYSTEM INTERFACE ${W2PP_TOML_INCLUDE_DIRS})
target_compile_definitions(w2pp_toml INTERFACE TOML_HEADER_ONLY=1)

# ---------------------------------------------------------------------------
# Settings: one validated TOML document shared by both servers.
#
# Kept separate from Basedef and the legacy ABI headers so parser/validation
# tests only depend on standard C++ layouts.
# ---------------------------------------------------------------------------

add_library(w2pp_config STATIC
  Code/config/Settings.cpp
  Code/config/Settings.h
  Code/config/RuntimeSettings.h
  Code/config/LegacyMigration.cpp
  Code/config/LegacyMigration.h
)

target_include_directories(w2pp_config PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/Code
)

target_link_libraries(w2pp_config PUBLIC w2pp_toml w2pp_version)

# One-time conversion of a legacy runtime tree into settings.toml/runtime.toml.
add_executable(settings-migrate
  Code/tools/settings_migrate.cpp
)

target_link_libraries(settings-migrate PRIVATE w2pp_config)

# ---------------------------------------------------------------------------
# Content packs: manifest, typed tables, validation and conversion.
#
# The model deliberately does not include Basedef.h. LegacyApply.cpp, which
# copies a validated snapshot into the legacy globals, lives in w2pp_core.
# ---------------------------------------------------------------------------

add_library(w2pp_content STATIC
  Code/content/Types.cpp
  Code/content/Types.h
  Code/content/ByteText.cpp
  Code/content/ByteText.h
  Code/content/Sha256.cpp
  Code/content/Sha256.h
  Code/content/MobFile.cpp
  Code/content/MobFile.h
  Code/content/MapData.cpp
  Code/content/MapData.h
  Code/content/Toml.h
  Code/content/Manifest.cpp
  Code/content/Manifest.h
  Code/content/Packs.cpp
  Code/content/Packs.h
  Code/content/Serialize.cpp
  Code/content/Serialize.h
  Code/content/Loader.cpp
  Code/content/Loader.h
  Code/content/Convert.cpp
  Code/content/Convert.h
  Code/content/ClientSalts.cpp
  Code/content/ClientSalts.h
)

target_include_directories(w2pp_content PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/Code
)

target_link_libraries(w2pp_content PUBLIC w2pp_toml)

add_executable(content-pack
  Code/tools/content_pack.cpp
)

target_link_libraries(content-pack PRIVATE w2pp_content w2pp_core)

# ---------------------------------------------------------------------------
# Shared core: code compiled into both servers.
# ---------------------------------------------------------------------------

add_library(w2pp_core STATIC
  Code/Basedef.cpp
  Code/AbiGuards.h
  Code/content/ContentRuntime.cpp
  Code/content/ContentRuntime.h
  Code/content/LegacyApply.cpp
  Code/content/LegacyApply.h
  Code/content/ClientArtifacts.cpp
  Code/content/ClientArtifacts.h
  Code/net/FrameCodec.cpp
  Code/net/FrameCodec.h
  Code/net/Protocol.h
  Code/net/Session.cpp
  Code/net/Session.h
  Code/net/Acceptor.cpp
  Code/net/Acceptor.h
  Code/net/Connector.cpp
  Code/net/Connector.h
  Code/net/Connection.cpp
  Code/net/Connection.h
  Code/net/BillingLink.cpp
  Code/net/BillingLink.h
  Code/net/RetryLadder.cpp
  Code/net/RetryLadder.h
  Code/net/LocalAddress.cpp
  Code/net/LocalAddress.h
  Code/host/Runtime.cpp
  Code/host/Runtime.h
  Code/platform/Clock.cpp
  Code/platform/Clock.h
  Code/platform/Diagnostics.cpp
  Code/platform/Diagnostics.h
  Code/platform/File.cpp
  Code/platform/File.h
  Code/platform/FileSystem.cpp
  Code/platform/FileSystem.h
  Code/platform/Path.cpp
  Code/platform/Path.h
)

target_include_directories(w2pp_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/Code
)

target_link_libraries(w2pp_core PUBLIC asio::asio Threads::Threads w2pp_config w2pp_content)

# ---------------------------------------------------------------------------
# TMSrv (game server)
# ---------------------------------------------------------------------------

set(TMSRV_SOURCES
  Code/TMSrv/App.cpp
  Code/TMSrv/CCastleZakum.cpp
  Code/TMSrv/CItem.cpp
  Code/TMSrv/CMob.cpp
  Code/TMSrv/CNPCGene.cpp
  Code/TMSrv/ContentApply.cpp
  Code/TMSrv/CReadFiles.cpp
  Code/TMSrv/CUser.cpp
  Code/TMSrv/CWarTower.cpp
  Code/TMSrv/GetFunc.cpp
  Code/TMSrv/GuildState.cpp
  Code/TMSrv/imple.cpp
  Code/TMSrv/MobKilled.cpp
  Code/TMSrv/ProcessClientMessage.cpp
  Code/TMSrv/ProcessDBMessage.cpp
  Code/TMSrv/ProcessSecMinTimer.cpp
  Code/TMSrv/SendFunc.cpp
  Code/TMSrv/Server.cpp
  Code/TMSrv/_MSG_AcceptParty.cpp
  Code/TMSrv/_MSG_AccountLogin.cpp
  Code/TMSrv/_MSG_AccountSecure.cpp
  Code/TMSrv/_MSG_Action.cpp
  Code/TMSrv/_MSG_ApplyBonus.cpp
  Code/TMSrv/_MSG_Attack.cpp
  Code/TMSrv/_MSG_Buy.cpp
  Code/TMSrv/_MSG_CapsuleInfo.cpp
  Code/TMSrv/_MSG_Challange.cpp
  Code/TMSrv/_MSG_ChallangeConfirm.cpp
  Code/TMSrv/_MSG_ChangeCity.cpp
  Code/TMSrv/_MSG_CharacterLogin.cpp
  Code/TMSrv/_MSG_CharacterLogout.cpp
  Code/TMSrv/_MSG_CombineItem.cpp
  Code/TMSrv/_MSG_CombineItemAgatha.cpp
  Code/TMSrv/_MSG_CombineItemAilyn.cpp
  Code/TMSrv/_MSG_CombineItemAlquimia.cpp
  Code/TMSrv/_MSG_CombineItemEhre.cpp
  Code/TMSrv/_MSG_CombineItemExtracao.cpp
  Code/TMSrv/_MSG_CombineItemLindy.cpp
  Code/TMSrv/_MSG_CombineItemOdin.cpp
  Code/TMSrv/_MSG_CombineItemShany.cpp
  Code/TMSrv/_MSG_CombineItemTiny.cpp
  Code/TMSrv/_MSG_CreateCharacter.cpp
  Code/TMSrv/_MSG_DeleteCharacter.cpp
  Code/TMSrv/_MSG_DeleteItem.cpp
  Code/TMSrv/_MSG_Deposit.cpp
  Code/TMSrv/_MSG_Deprivate.cpp
  Code/TMSrv/_MSG_DropItem.cpp
  Code/TMSrv/_MSG_GetItem.cpp
  Code/TMSrv/_MSG_GuildAlly.cpp
  Code/TMSrv/_MSG_InviteGuild.cpp
  Code/TMSrv/_MSG_MessageChat.cpp
  Code/TMSrv/_MSG_MessageWhisper.cpp
  Code/TMSrv/_MSG_Motion.cpp
  Code/TMSrv/_MSG_NoViewMob.cpp
  Code/TMSrv/_MSG_PKMode.cpp
  Code/TMSrv/_MSG_PutoutSeal.cpp
  Code/TMSrv/_MSG_Quest.cpp
  Code/TMSrv/_MSG_QuitTrade.cpp
  Code/TMSrv/_MSG_RemoveParty.cpp
  Code/TMSrv/_MSG_ReqBuy.cpp
  Code/TMSrv/_MSG_ReqRanking.cpp
  Code/TMSrv/_MSG_REQShopList.cpp
  Code/TMSrv/_MSG_ReqTeleport.cpp
  Code/TMSrv/_MSG_ReqTradeList.cpp
  Code/TMSrv/_MSG_Restart.cpp
  Code/TMSrv/_MSG_Sell.cpp
  Code/TMSrv/_MSG_SendAutoTrade.cpp
  Code/TMSrv/_MSG_SendReqParty.cpp
  Code/TMSrv/_MSG_SetShortSkill.cpp
  Code/TMSrv/_MSG_SplitItem.cpp
  Code/TMSrv/_MSG_Trade.cpp
  Code/TMSrv/_MSG_TradingItem.cpp
  Code/TMSrv/_MSG_UpdateItem.cpp
  Code/TMSrv/_MSG_UseItem.cpp
  Code/TMSrv/_MSG_War.cpp
  Code/TMSrv/_MSG_Withdraw.cpp
)

set(TMSRV_HEADERS
  Code/Basedef.h
  Code/ItemEffect.h
  Code/TMSrv/CCastleZakum.h
  Code/TMSrv/CItem.h
  Code/TMSrv/CMob.h
  Code/TMSrv/CNPCGene.h
  Code/TMSrv/CReadFiles.h
  Code/TMSrv/CUser.h
  Code/TMSrv/CWarTower.h
  Code/TMSrv/GetFunc.h
  Code/TMSrv/GuildState.h
  Code/TMSrv/Language.h
  Code/TMSrv/ProcessClientMessage.h
  Code/TMSrv/ProcessDBMessage.h
  Code/TMSrv/SendFunc.h
  Code/TMSrv/Server.h
)

add_executable(tmsrv
  ${TMSRV_SOURCES}
  ${TMSRV_HEADERS}
)

target_include_directories(tmsrv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Code/TMSrv)
target_link_libraries(tmsrv PRIVATE w2pp_core)

# ---------------------------------------------------------------------------
# DBSrv
# ---------------------------------------------------------------------------

set(DBSRV_SOURCES
  Code/DBSrv/App.cpp
  Code/DBSrv/CFileDB.cpp
  Code/DBSrv/CRanking.cpp
  Code/DBSrv/CUser.cpp
  Code/DBSrv/GuildState.cpp
  Code/DBSrv/Server.cpp
)

set(DBSRV_HEADERS
  Code/Basedef.h
  Code/ItemEffect.h
  Code/DBSrv/CFileDB.h
  Code/DBSrv/CRanking.h
  Code/DBSrv/CUser.h
  Code/DBSrv/GuildState.h
  Code/DBSrv/Server.h
)

add_executable(dbsrv
  ${DBSRV_SOURCES}
  ${DBSRV_HEADERS}
)

target_include_directories(dbsrv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Code/DBSrv)
target_link_libraries(dbsrv PRIVATE w2pp_core w2pp_storage)

# ---------------------------------------------------------------------------
# Optional release tree
#
# The old MSBuild projects wrote into ..\release\<Project>\run. No preset does
# that any more: the build tree is the normal run location, and a build copies
# the servers next to an existing runtime tree only when the operator passes an
# explicit -DW2PP_RELEASE_ROOT=<path>.
# ---------------------------------------------------------------------------

set(W2PP_RELEASE_ROOT "" CACHE PATH
    "Optional release tree that receives the built server executables")

function(w2pp_copy_to_release target folder)
  if(W2PP_RELEASE_ROOT)
    set(release_dir "${W2PP_RELEASE_ROOT}/${folder}/run")
    # Copy the PDB next to the executable when the configuration produces one
    # (Debug does, Release does not), so a debugger attached to the release
    # tree always resolves symbols for the exact binary it is running.
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
      set(pdb_arg "-DPDB_FILE=$<TARGET_PDB_FILE:${target}>")
    else()
      set(pdb_arg "-DPDB_FILE=")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND}
              "-DEXE_FILE=$<TARGET_FILE:${target}>"
              "${pdb_arg}"
              "-DDEST_DIR=${release_dir}"
              -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy_to_release.cmake"
      COMMENT "Copying ${target} to ${release_dir}"
      VERBATIM)
  endif()
endfunction()

w2pp_copy_to_release(tmsrv TMSRV)
w2pp_copy_to_release(dbsrv DBSRV)

# ---------------------------------------------------------------------------
# Install layout and release archive
#
# The install rules are the single description of a deployable payload: the
# servers land under <prefix>/<SRV>/run so the executable-relative ../../Common
# content root keeps working, the operator CLIs land in bin/, and the sample
# settings document and the service definitions land in share/ and their own
# directories. Nothing operator-owned is installed: no settings.toml,
# runtime.toml, log, content pack or credential.
#
# The archive is Linux-only because it is the Linux x86_64 Release artifact
# published on version tags. The rules themselves are harmless on Windows and
# stay inert without an install or package step.
# ---------------------------------------------------------------------------

set(W2PP_INSTALL_SERVER_DIR_TMSRV "TMSRV/run")
set(W2PP_INSTALL_SERVER_DIR_DBSRV "DBSRV/run")

install(TARGETS tmsrv RUNTIME DESTINATION ${W2PP_INSTALL_SERVER_DIR_TMSRV})
install(TARGETS dbsrv RUNTIME DESTINATION ${W2PP_INSTALL_SERVER_DIR_DBSRV})
install(TARGETS content-pack dbimport settings-migrate RUNTIME DESTINATION bin)

install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/settings.sample.toml
        DESTINATION share)

# One generated version file next to the sample settings, written from the same
# project version the binaries report.
file(WRITE "${W2PP_GENERATED_INCLUDE_DIR}/w2pp-version.txt"
     "${PROJECT_NAME} ${PROJECT_VERSION}\n")
install(FILES "${W2PP_GENERATED_INCLUDE_DIR}/w2pp-version.txt"
        DESTINATION share)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Service and retention assets are packaged from their repository location,
  # which stays the source of truth.
  install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/environments/linux/systemd/
          DESTINATION systemd
          FILES_MATCHING PATTERN "*.service" PATTERN "*.timer" PATTERN "*.example")
  install(PROGRAMS
          ${CMAKE_CURRENT_SOURCE_DIR}/environments/linux/scripts/log-retention.sh
          DESTINATION bin)
  install(PROGRAMS
          ${CMAKE_CURRENT_SOURCE_DIR}/environments/linux/install.sh
          DESTINATION .)

  set(CPACK_GENERATOR "TGZ")
  set(CPACK_PACKAGE_NAME "w2pp")
  set(CPACK_PACKAGE_VENDOR "W2PP")
  set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
      "W2PP headless game and DB servers for Linux x86_64")
  set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
  set(CPACK_PACKAGE_FILE_NAME
      "w2pp-${PROJECT_VERSION}-${W2PP_TARGET_ARCH}")
  # One top-level directory keeps unpacking from scattering files into the
  # current directory and makes the unpacked tree a valid runtime root.
  set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
  set(CPACK_SOURCE_GENERATOR "")
  include(CPack)
endif()


# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

include(CTest)

option(W2PP_DB_TESTS
  "Run PostgreSQL storage integration tests through the Compose test stack"
  ON)

if(BUILD_TESTING)
  find_package(Catch2 CONFIG REQUIRED)
  include(Catch)

  add_executable(w2pp_tests
    tests/placeholder.cpp
    tests/codec/CodecTests.cpp
    tests/codec/LegacyReferenceTests.cpp
    tests/platform/PlatformTests.cpp
    tests/config/SettingsTests.cpp
    tests/config/MigrationTests.cpp
    tests/content/ByteTextTests.cpp
    tests/content/ContentTests.cpp
    tests/content/PackTests.cpp
    tests/content/ArtifactTests.cpp
    tests/content/ApplyTests.cpp
    tests/content/FidelityTests.cpp
    tests/content/MapPackTests.cpp
    tests/content/MobPackTests.cpp
    tests/content/MerchantPackTests.cpp
    tests/net/TransportTests.cpp
    tests/net/RetryLadderTests.cpp
    tests/net/BillingTests.cpp
    tests/net/ClientLinkTests.cpp
    tests/host/RuntimeTests.cpp
    tests/storage/RecordCodecTests.cpp
    tests/storage/GuildStateLegacyTests.cpp
    tests/security/SecurityTests.cpp
  )

  target_link_libraries(w2pp_tests PRIVATE
    Catch2::Catch2WithMain w2pp_core w2pp_storage)
  target_compile_definitions(w2pp_tests PRIVATE
    W2PP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  )

  catch_discover_tests(w2pp_tests)

  # Database integration binary. It is run as a whole by CTest through the
  # container runners, so its cases are not registered individually.
  add_executable(w2pp_db_tests
    tests/db/DbMain.cpp
    tests/db/DbTests.cpp
    tests/db/SchemaTests.cpp
    tests/db/RepositoryTests.cpp
    tests/db/GrantTests.cpp
    tests/db/ConnectionTests.cpp
    tests/db/GuildRepositoryTests.cpp
    tests/db/ImportTests.cpp
  )

  target_link_libraries(w2pp_db_tests PRIVATE
    Catch2::Catch2WithMain w2pp_storage w2pp_core)
  target_compile_definitions(w2pp_db_tests PRIVATE
    W2PP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  )

  if(WIN32)
    find_program(W2PP_PWSH pwsh)
    if(NOT W2PP_PWSH)
      set(W2PP_PWSH powershell)
    endif()

    add_test(
      NAME platform-dependency-check
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/tools/check_platform_dependencies.ps1"
              -CodeDir "${CMAKE_SOURCE_DIR}/Code"
    )
    set_tests_properties(platform-dependency-check PROPERTIES
      LABELS static
      TIMEOUT 120
    )

    add_test(
      NAME dbsrv-loopback
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/integration/dbsrv_loopback.ps1"
              -ExeDir "$<TARGET_FILE_DIR:dbsrv>"
              -CommonDir "$<TARGET_FILE_DIR:dbsrv>/../../Common"
    )
    set_tests_properties(dbsrv-loopback PROPERTIES
      LABELS integration
      TIMEOUT 180
      SKIP_RETURN_CODE 77
    )

    add_test(
      NAME tmsrv-smoke
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/integration/tmsrv_smoke.ps1"
              -ExeDir "$<TARGET_FILE_DIR:tmsrv>"
              -CommonDir "$<TARGET_FILE_DIR:tmsrv>/../../Common"
    )
    set_tests_properties(tmsrv-smoke PROPERTIES
      LABELS integration
      TIMEOUT 120
    )

    add_test(
      NAME dbsrv-db-smoke
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/integration/dbsrv_db_smoke.ps1"
              -ExeDir "$<TARGET_FILE_DIR:dbsrv>"
              -CommonDir "$<TARGET_FILE_DIR:dbsrv>/../../Common"
    )
    set_tests_properties(dbsrv-db-smoke PROPERTIES
      LABELS integration
      TIMEOUT 180
      SKIP_RETURN_CODE 77
    )

    add_test(
      NAME dbsrv-db-paths
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/integration/dbsrv_db_paths.ps1"
              -ExeDir "$<TARGET_FILE_DIR:dbsrv>"
              -CommonDir "$<TARGET_FILE_DIR:dbsrv>/../../Common"
    )
    set_tests_properties(dbsrv-db-paths PROPERTIES
      LABELS integration
      TIMEOUT 300
      SKIP_RETURN_CODE 77
    )

    add_test(
      NAME dbsrv-operator-sql
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/integration/dbsrv_operator_sql.ps1"
              -ExeDir "$<TARGET_FILE_DIR:dbsrv>"
    )
    set_tests_properties(dbsrv-operator-sql PROPERTIES
      LABELS integration
      TIMEOUT 180
      SKIP_RETURN_CODE 77
    )

    add_test(
      NAME guild-state-restart
      COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
              -File "${CMAKE_SOURCE_DIR}/tests/db/run_db_tests.ps1"
              -Command "& '${CMAKE_SOURCE_DIR}/tests/integration/guild_state_restart.ps1' -ExeDir '$<TARGET_FILE_DIR:dbsrv>' -CommonDir '$<TARGET_FILE_DIR:dbsrv>/../../Common'"
    )
    set_tests_properties(guild-state-restart PROPERTIES
      LABELS "integration;db"
      TIMEOUT 300
      SKIP_RETURN_CODE 77
    )
  elseif(UNIX)
    add_test(
      NAME platform-dependency-check
      COMMAND ${CMAKE_COMMAND}
              "-DCODE_DIR=${CMAKE_SOURCE_DIR}/Code"
              -P "${CMAKE_SOURCE_DIR}/tests/tools/check_platform_dependencies.cmake"
    )
    set_tests_properties(platform-dependency-check PROPERTIES
      LABELS static
      TIMEOUT 120
    )

    find_program(W2PP_BASH bash)
    if(NOT W2PP_BASH)
      message(FATAL_ERROR "bash is required for the POSIX smoke test")
    endif()

    # The packaged servers must need only system libraries: a new shared
    # dependency or a build-tree RPATH would break a clean host.
    add_test(
      NAME release-dependency-closure
      COMMAND ${W2PP_BASH} "${CMAKE_SOURCE_DIR}/tests/tools/check_release_dependencies.sh"
              $<TARGET_FILE:dbsrv> $<TARGET_FILE:tmsrv>
    )
    set_tests_properties(release-dependency-closure PROPERTIES
      LABELS static
      TIMEOUT 60
    )

    add_test(
      NAME posix-smoke
      COMMAND ${W2PP_BASH} "${CMAKE_SOURCE_DIR}/tests/integration/posix_smoke.sh"
              --exe-dir "$<TARGET_FILE_DIR:tmsrv>"
              --source-dir "${CMAKE_SOURCE_DIR}"
    )
    set_tests_properties(posix-smoke PROPERTIES
      LABELS integration
      TIMEOUT 120
      SKIP_RETURN_CODE 77
    )

    # Release payload: unpacks the packaged archive, installs it with install.sh
    # and runs both servers from the installed tree. The archive is produced by
    # `cpack`, so the test skips when it has not been built.
    add_test(
      NAME release-payload-smoke
      COMMAND ${W2PP_BASH} "${CMAKE_SOURCE_DIR}/tests/integration/release_payload_smoke.sh"
              --archive "${CMAKE_BINARY_DIR}/w2pp-${PROJECT_VERSION}-${W2PP_TARGET_ARCH}.tar.gz"
              --source-dir "${CMAKE_SOURCE_DIR}"
    )
    set_tests_properties(release-payload-smoke PROPERTIES
      LABELS integration
      TIMEOUT 300
      SKIP_RETURN_CODE 77
    )

    # Container smoke: the same archive, run on a stock ubuntu:24.04 with nothing
    # installed, which proves the runtime dependency closure in a clean image.
    add_test(
      NAME release-container-smoke
      COMMAND ${W2PP_BASH} "${CMAKE_SOURCE_DIR}/tests/integration/release_container_smoke.sh"
              --archive "${CMAKE_BINARY_DIR}/w2pp-${PROJECT_VERSION}-${W2PP_TARGET_ARCH}.tar.gz"
              --source-dir "${CMAKE_SOURCE_DIR}"
    )
    set_tests_properties(release-container-smoke PROPERTIES
      LABELS integration
      TIMEOUT 300
      SKIP_RETURN_CODE 77
    )
  endif()

  # Every binary reports the same version the release archive and the packaged
  # version file carry. The dots are escaped so "1.0.0" cannot match a looser
  # string, and the program name is part of the pattern so a binary that prints
  # the wrong name also fails.
  string(REPLACE "." "\\." W2PP_VERSION_PATTERN "${CMAKE_PROJECT_VERSION}")
  foreach(w2pp_version_target
      tmsrv dbsrv content-pack dbimport settings-migrate)
    add_test(
      NAME version-${w2pp_version_target}
      COMMAND $<TARGET_FILE:${w2pp_version_target}> --version
    )
    set_tests_properties(version-${w2pp_version_target} PROPERTIES
      LABELS static
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION "^${w2pp_version_target} ${W2PP_VERSION_PATTERN}"
    )
  endforeach()

  # Portable static guard: server sources must not reintroduce the legacy
  # loaders, dormant NPC export state or production debug dumps.
  add_test(
    NAME legacy-surface-check
    COMMAND ${CMAKE_COMMAND}
            "-DCODE_DIR=${CMAKE_SOURCE_DIR}/Code"
            -P "${CMAKE_SOURCE_DIR}/tests/tools/check_removed_legacy_surface.cmake"
  )
  set_tests_properties(legacy-surface-check PROPERTIES
    LABELS static
    TIMEOUT 120
  )

  # Login probe: developer tool that plays one _MSG_AccountLogin against a
  # running server and prints the replies.
  add_executable(login_probe
    tests/tools/login_probe.cpp
  )
  target_link_libraries(login_probe PRIVATE w2pp_core)

  # Database-backed login probe: plays one _MSG_DBAccountLogin directly
  # against DBSrv so the PostgreSQL admission path can be checked without
  # TMSrv or a game client.
  add_executable(db_login_probe
    tests/tools/db_login_probe.cpp
  )
  target_link_libraries(db_login_probe PRIVATE w2pp_core)

  # MAC block probe: stub DBSrv plus one game client, used by the TMSrv smoke
  # test to check a blocked and an allowed login.
  add_executable(mac_block_probe
    tests/tools/mac_block_probe.cpp
  )
  target_link_libraries(mac_block_probe PRIVATE w2pp_core)

  # Protocol-level path probe: character create/delete/arch/transfer, capsule
  # put-in/take-out and NP admin requests against a running DBSrv.
  add_executable(db_path_probe
    tests/tools/db_path_probe.cpp
  )
  target_link_libraries(db_path_probe PRIVATE w2pp_core)

  add_executable(guild_probe
    tests/tools/guild_probe.cpp
  )
  target_link_libraries(guild_probe PRIVATE w2pp_core)

  # Writes a minimal legacy account/char tree for importer and login smoke
  # tests.
  add_executable(legacy_fixture
    tests/tools/legacy_fixture.cpp
  )
  target_link_libraries(legacy_fixture PRIVATE w2pp_core)

  # Writes the deterministic legacy mob/spawn fixture used by the content
  # tests and the server smoke trees.
  add_executable(content_fixture
    tests/tools/content_fixture.cpp
  )
  target_link_libraries(content_fixture PRIVATE w2pp_content)

  # Database integration: one CTest entry that owns the Compose lifecycle.
  find_program(W2PP_DOCKER docker)
  if(W2PP_DB_TESTS AND W2PP_DOCKER)
    if(WIN32)
      add_test(
        NAME db-integration
        COMMAND ${W2PP_PWSH} -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_SOURCE_DIR}/tests/db/run_db_tests.ps1"
                -Command "& '$<TARGET_FILE:w2pp_db_tests>'"
      )
    else()
      add_test(
        NAME db-integration
        COMMAND ${W2PP_BASH} "${CMAKE_SOURCE_DIR}/tests/db/run_db_tests.sh"
                -- "$<TARGET_FILE:w2pp_db_tests>"
      )
    endif()

    set_tests_properties(db-integration PROPERTIES
      LABELS "integration;db"
      TIMEOUT 600
      SKIP_RETURN_CODE 77
    )
  elseif(W2PP_DB_TESTS)
    message(STATUS
      "db-integration disabled: Docker was not found on PATH "
      "(configure with -DW2PP_DB_TESTS=OFF to silence this message)")
  else()
    message(STATUS "db-integration disabled by -DW2PP_DB_TESTS=OFF")
  endif()
endif()

