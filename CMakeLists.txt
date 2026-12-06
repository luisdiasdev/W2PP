cmake_minimum_required(VERSION 3.25)

project(w2pp VERSION 1.0.0 LANGUAGES C CXX)

# Supported targets: Windows x86 (Win32), Windows x64, Linux i386 and Linux
# x86_64. The on-disk and on-wire layouts are pinned to the Win32 x86 ABI, so
# the compiler target is verified rather than the pointer width alone: a 32-bit
# ARM or 64-bit ARM toolchain would otherwise pass a pointer-width-only gate and
# silently produce records the closed-source client cannot read.
if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR
    "w2pp supports Windows x86, Windows x64, Linux i386 and Linux x86_64 only; "
    "${CMAKE_SYSTEM_NAME} is not supported. Configure on Windows with "
    "`cmake --preset x86-debug`/`x86-release`/`x64-debug`/`x64-release` or on "
    "Linux with `cmake --preset linux-x86-debug`/`linux-x86-release`/"
    "`linux-x64-debug`/`linux-x64-release`.")
endif()

include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "${CMAKE_CXX_FLAGS}")
set(CMAKE_REQUIRED_QUIET ON)

if(WIN32)
  # MSVC and clang-cl expose the compiler target through _M_IX86/_M_X64 (and
  # _M_ARM/_M_ARM64 for the architectures w2pp does not support).
  check_cxx_source_compiles([[
    #if !defined(_M_IX86)
    #error not a Win32 x86 target
    #endif
    static_assert(sizeof(void *) == 4, "Win32 x86 requires 32-bit pointers");
    int main() { return 0; }
  ]] W2PP_TARGET_WIN32_X86)

  check_cxx_source_compiles([[
    #if !defined(_M_X64)
    #error not a Windows x64 target
    #endif
    static_assert(sizeof(void *) == 8, "Windows x64 requires 64-bit pointers");
    int main() { return 0; }
  ]] W2PP_TARGET_WINDOWS_X64)

  if(W2PP_TARGET_WIN32_X86)
    set(W2PP_TARGET_ARCH "win32-x86")
  elseif(W2PP_TARGET_WINDOWS_X64)
    set(W2PP_TARGET_ARCH "windows-x64")
  else()
    check_cxx_source_compiles([[
      #if !defined(_M_ARM) && !defined(_M_ARM64)
      #error not an ARM target
      #endif
      int main() { return 0; }
    ]] W2PP_TARGET_WINDOWS_ARM)
    if(W2PP_TARGET_WINDOWS_ARM)
      message(FATAL_ERROR
        "w2pp does not support Windows on ARM. Configure with "
        "`cmake --preset x86-debug`/`x64-debug` (or the matching Release "
        "preset).")
    endif()
    message(FATAL_ERROR
      "w2pp supports Windows x86 (Win32) and Windows x64 only; this "
      "toolchain targets an unsupported architecture. Configure with "
      "`cmake --preset x86-debug`/`x64-debug` (or the matching Release preset).")
  endif()
else()
  # Linux: GCC/Clang expose the target through __i386__/__x86_64__, and the
  # pointer width has to agree with the detected architecture so a mixed
  # toolchain fails instead of producing a binary with the wrong layout.
  check_cxx_source_compiles([[
    #if !defined(__i386__)
    #error not an i386 target
    #endif
    static_assert(sizeof(void *) == 4, "Linux i386 requires 32-bit pointers");
    int main() { return 0; }
  ]] W2PP_TARGET_LINUX_I386)

  check_cxx_source_compiles([[
    #if !defined(__x86_64__)
    #error not an x86_64 target
    #endif
    static_assert(sizeof(void *) == 8, "Linux x86_64 requires 64-bit pointers");
    int main() { return 0; }
  ]] W2PP_TARGET_LINUX_X86_64)

  if(W2PP_TARGET_LINUX_I386)
    set(W2PP_TARGET_ARCH "linux-i386")
  elseif(W2PP_TARGET_LINUX_X86_64)
    set(W2PP_TARGET_ARCH "linux-x86_64")
  else()
    check_cxx_source_compiles([[
      #if !defined(__arm__) && !defined(__aarch64__)
      #error not an ARM target
      #endif
      int main() { return 0; }
    ]] W2PP_TARGET_LINUX_ARM)
    if(W2PP_TARGET_LINUX_ARM)
      message(FATAL_ERROR
        "w2pp does not support Linux on ARM. Configure with "
        "`cmake --preset linux-x86-debug` or `cmake --preset linux-x64-debug` "
        "(or the matching Release preset).")
    endif()
    message(FATAL_ERROR
      "w2pp supports Linux i386 and Linux x86_64 only; this toolchain targets "
      "an unsupported architecture. Configure with "
      "`cmake --preset linux-x86-debug` or `cmake --preset linux-x64-debug` "
      "(or the matching Release preset).")
  endif()
endif()

message(STATUS "w2pp target architecture: ${W2PP_TARGET_ARCH}")

# Linux i386: reproduce the Win32 x86 layout instead of inheriting the i386
# System V defaults. -malign-double aligns long long/double to 8 bytes and
# _TIME_BITS=64 gives the persisted fields the 64-bit time_t MSVC uses. Project
# targets only; vcpkg-built dependencies keep their platform default. Linux
# x86_64 already has the 8-byte alignment and 64-bit time_t, so it only gains
# the time_t assertion.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  if(W2PP_TARGET_LINUX_I386)
    add_compile_options(-malign-double)
    add_compile_definitions(_TIME_BITS=64 _FILE_OFFSET_BITS=64)

    set(CMAKE_REQUIRED_DEFINITIONS -D_TIME_BITS=64 -D_FILE_OFFSET_BITS=64)
    check_cxx_source_compiles("
      #include <time.h>
      static_assert(sizeof(void *) == 4, \"w2pp requires 32-bit pointers\");
      static_assert(sizeof(time_t) == 8, \"w2pp requires a 64-bit time_t\");
      int main() { return 0; }
    " W2PP_LINUX_I386_ABI)
    set(CMAKE_REQUIRED_DEFINITIONS)

    if(NOT W2PP_LINUX_I386_ABI)
      message(FATAL_ERROR
        "The Linux i386 build requires a 32-bit i386 toolchain with 64-bit "
        "time_t (gcc-multilib/g++-multilib/libc6-dev-i386 and glibc >= 2.34). "
        "Install the 32-bit multilib packages and reconfigure with "
        "`cmake --preset linux-x86-debug` or `cmake --preset linux-x86-release`.")
    endif()
  else()
    check_cxx_source_compiles("
      #include <time.h>
      static_assert(sizeof(time_t) == 8, \"w2pp requires a 64-bit time_t\");
      int main() { return 0; }
    " W2PP_LINUX_X86_64_ABI)

    if(NOT W2PP_LINUX_X86_64_ABI)
      message(FATAL_ERROR
        "The Linux x86_64 build requires a 64-bit time_t. Reconfigure with "
        "`cmake --preset linux-x64-debug` or `cmake --preset linux-x64-release`.")
    endif()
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
# The vcpkg port ships a static library built with the plain i386 System V ABI,
# while every Linux i386 project target is compiled with -malign-double to match
# Win32 x86.
# Linking that library mixes two different layouts of toml++'s own value/table
# types, and toml++ then misreads parsed values (for example every integer is
# returned as 0). Use the header-only mode instead, which keeps the parser and
# its callers in the same translation unit and therefore on the same ABI. Do not
# link tomlplusplus::tomlplusplus: its INTERFACE options force
# -DTOML_HEADER_ONLY=0.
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
# tests do not depend on the 32-bit layout flags.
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

target_link_libraries(w2pp_config PUBLIC w2pp_toml)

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
# Legacy release tree
#
# The old MSBuild projects wrote into ..\release\<Project>\run. Keep that
# workflow available on Windows: the built executables are copied next to their
# data so they can be started from the existing release tree. On Linux the copy
# is opt-in (the build tree is the normal run location). Override the root with
# -DW2PP_RELEASE_ROOT=<path> (or an empty value to disable the copy).
# ---------------------------------------------------------------------------

if(W2PP_TARGET_WIN32_X86)
  set(_w2pp_release_root_default "${CMAKE_CURRENT_SOURCE_DIR}/../release")
else()
  # Windows x64 would overwrite the Win32 x86 executables and PDBs in the
  # shared release tree, so its copy is opt-in too. Pass an explicit
  # -DW2PP_RELEASE_ROOT=<path> to populate a prepared x64 tree.
  set(_w2pp_release_root_default "")
endif()

set(W2PP_RELEASE_ROOT "${_w2pp_release_root_default}" CACHE PATH
    "Legacy release tree that receives the built server executables (opt-in unless preset to the Win32 x86 tree)")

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

  # Catch2 is prebuilt by vcpkg with the platform default alignment, while the
  # Linux i386 project targets use -malign-double to reproduce the Win32 x86
  # layout. The Catch2 Session/ConfigData carry doubles, so the translation unit
  # that constructs the session must use the library's layout or the two
  # disagree and Catch2 reports spurious startup exceptions. Keep it isolated in
  # DbMain.cpp, which includes no legacy-ABI headers. Linux x86_64 needs no
  # override because its default alignment already matches.
  if(W2PP_TARGET_LINUX_I386 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(tests/db/DbMain.cpp PROPERTIES
      COMPILE_OPTIONS "-mno-align-double")
  endif()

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
  endif()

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

