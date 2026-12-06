# build/cmake-vcpkg Specification

## Purpose

Makes both server binaries and their tests build reproducibly from a single CMake project with vcpkg-managed, pinned dependencies on Windows x64 and Linux x86_64.

## Requirements

### Requirement: Pinned dependency manifest

Third-party dependencies SHALL be declared in a vcpkg manifest with a pinned
baseline. A clean checkout SHALL resolve the same dependency versions without
relying on machine-global installs or floating SDK selections. The manifest
SHALL include the PostgreSQL client library and the BCrypt implementation used
by the DB server, and every dependency SHALL remain available for every
supported target: Windows x86, Windows x64, Linux i386 and Linux x86_64.

#### Scenario: Clean machine build

- **GIVEN** a checkout with no prior package cache
- **WHEN** the documented configure command runs with vcpkg available
- **THEN** dependencies resolve from the manifest at the pinned versions and the build proceeds

#### Scenario: Dependency version drift

- **WHEN** the manifest baseline is unchanged
- **THEN** two machines configure the same third-party versions instead of picking up whatever is installed globally

#### Scenario: No Boost dependency

- **WHEN** the transport dependency is configured
- **THEN** it builds in standalone mode and the build does not require or link Boost

#### Scenario: Database and hashing dependencies are declared

- **WHEN** the manifest is inspected
- **THEN** the PostgreSQL client and BCrypt dependencies are listed with the shared baseline and no dependency is resolved from a machine-global install

#### Scenario: Dependency unavailable for a supported target

- **WHEN** a declared dependency cannot be built for a supported triplet
- **THEN** configure fails with a message naming the dependency and the triplet instead of producing a binary with a substituted or missing library

#### Scenario: x64 triplet availability

- **WHEN** the manifest is resolved for the `x64-windows` or `x64-linux` triplet
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the same pinned baseline

### Requirement: CMake build targets

The build SHALL define a shared core library plus separate game-server,
DB-server and test executables. All targets SHALL build for Windows x86,
Windows x64, Linux i386 and Linux x86_64, and SHALL be configurable in Debug
and Release. Unsupported platforms and architectures SHALL fail configure with
a clear message.

#### Scenario: Build both servers

- **WHEN** the build is run for a supported target and configuration
- **THEN** the game server and DB server executables are produced with the shared core linked

#### Scenario: Build tests

- **WHEN** the test target is built
- **THEN** a test executable is produced and registered with CTest

#### Scenario: Unsupported architecture

- **WHEN** a configuration other than a supported x86/x64 target is requested
- **THEN** configure fails with a clear message rather than silently producing a mismatched binary

#### Scenario: Unsupported Windows architecture

- **WHEN** a Windows configuration other than Win32 x86 or Windows x64 is requested
- **THEN** configure fails with a clear message rather than silently producing a mismatched binary

#### Scenario: Unsupported Linux architecture

- **WHEN** a Linux configuration other than i386 or x86_64 is requested
- **THEN** configure fails with a clear message

#### Scenario: Unsupported platform

- **WHEN** configure runs on a platform other than Windows or Linux
- **THEN** configure fails with a clear message naming the supported targets

#### Scenario: Existing Windows x86 presets remain available

- **GIVEN** a developer configures the existing `x86-debug` or `x86-release` preset
- **WHEN** the build runs
- **THEN** the Win32 x86 targets are produced with the existing CRT and release-tree behavior

#### Scenario: Existing Linux i386 preset remains available

- **GIVEN** a developer configures the existing `linux-x86-debug` or `linux-x86-release` preset
- **WHEN** the build runs
- **THEN** the i386 targets are produced with the existing ABI flags

### Requirement: Consistent runtime library linkage

On Windows, Debug builds SHALL link the debug CRT and Release builds SHALL link
the release CRT for both x86 and x64, and no Release artifact SHALL import
debug runtime libraries. On Linux, each configuration SHALL use the
toolchain's system C++ runtime consistently across all targets.

#### Scenario: Release binary inspection

- **WHEN** a Windows Release executable's imports are inspected
- **THEN** only release runtime libraries appear and no debug runtime DLL is required

#### Scenario: Mixed configuration link

- **WHEN** targets are built in the same configuration
- **THEN** all targets in that configuration use the matching runtime library

#### Scenario: Linux runtime selection

- **WHEN** Linux targets are linked in Debug or Release
- **THEN** every target uses the same system C++ runtime and no debug CRT is required

#### Scenario: Windows x64 runtime selection

- **WHEN** Windows x64 targets are linked in Debug or Release
- **THEN** they use the matching MSVC runtime and no Win32 x86 or debug runtime library is mixed in

### Requirement: Preserved source and ABI assumptions

The build SHALL preserve the 12-byte wire header and the existing account,
character, capsule and selected-character record sizes and field offsets on
every supported target. Layout-sensitive records SHALL use fixed-width integer
fields and SHALL NOT depend on pointer width, the platform width of `long`, or
the LLP64/LP64 data model. The C++ standard and default struct packing SHALL be
selected explicitly. On Linux i386, the build SHALL explicitly select the
`long long`/`double` alignment and `time_t` width that match the Win32 x86 ABI.

#### Scenario: Structure size check

- **WHEN** the build compiles the protocol and persistence structures on Windows x86, Windows x64, Linux i386 or Linux x86_64
- **THEN** a compile-time size check confirms the expected header and record sizes

#### Scenario: Win32-compatible Linux layout

- **WHEN** the Linux i386 target compiles the guarded structures
- **THEN** the header and account, character, capsule and selected-character record sizes and field offsets match the Win32 x86 values

#### Scenario: LP64 toolset

- **WHEN** the Linux x86_64 toolchain compiles a guarded record
- **THEN** its size and on-disk byte layout match the Windows x86 build

#### Scenario: LLP64 toolset

- **WHEN** the Windows x64 toolchain compiles a guarded record
- **THEN** its size and on-disk byte layout match the Windows x86 build

#### Scenario: Pointer-width independence

- **WHEN** the same guarded record is compiled for a 32-bit and a 64-bit target
- **THEN** its size and layout do not depend on the pointer width, the platform width of `long`, or the LLP64/LP64 data model

#### Scenario: Toolset change

- **WHEN** a newer compiler is installed on a supported build machine
- **THEN** the project still selects the intended language standard, alignment and packing rather than silently changing layout

### Requirement: Automated test execution

The project SHALL expose a single test command per supported target that runs
the transport codec, platform, host and SQL-layer tests without requiring live
game clients, external servers or content files. SQL-layer integration tests
SHALL provision their own PostgreSQL instance from a repository-managed Compose
definition and SHALL use a throwaway database. Windows x86 and x64 SHALL retain
their integration harnesses; Linux i386 and x86_64 SHALL provide the equivalent
POSIX smoke test.

#### Scenario: Codec regression

- **WHEN** the test suite runs
- **THEN** handshake, framing, obfuscation round-trip, checksum and size-window cases are exercised and any mismatch fails the run

#### Scenario: Loopback transport

- **WHEN** the integration test runs
- **THEN** a listener and client exchange a valid frame over the loopback interface and the decoded payload matches

#### Scenario: Linux test command

- **WHEN** the Linux test preset runs
- **THEN** the unit tests and the Linux POSIX smoke test execute and any failure fails the run

#### Scenario: Linux x86_64 test command

- **WHEN** the `linux-x64-debug` or `linux-x64-release` test preset runs
- **THEN** the unit tests and `posix-smoke` execute and any failure fails the run

#### Scenario: Windows x86 test command

- **WHEN** the `x86-debug` or `x86-release` test preset runs
- **THEN** the unit tests and the Windows integration harnesses execute against the Win32 x86 binaries and any failure fails the run

#### Scenario: Windows x64 test command

- **WHEN** the `x64-debug` or `x64-release` test preset runs
- **THEN** the unit tests and the Windows integration harnesses execute against the x64 binaries and any failure fails the run

#### Scenario: Missing test dependency

- **WHEN** the test target is configured but the test framework is unavailable
- **THEN** configure fails clearly instead of producing a build that silently omits tests

#### Scenario: SQL layer integration test

- **WHEN** the database integration test runs
- **THEN** a PostgreSQL 19 instance is started from the repository Compose definition, the schema is applied to a throwaway database, the SQL-layer cases run, and the instance is torn down afterwards

#### Scenario: Database test isolation

- **GIVEN** a database container already used by another run
- **WHEN** the integration test starts
- **THEN** it uses its own database or schema and leaves pre-existing data unmodified

#### Scenario: Container runtime unavailable

- **WHEN** the database integration test cannot start its container
- **THEN** the test fails with a message naming the unavailable runtime instead of silently passing without exercising the SQL layer

### Requirement: Legacy build artifacts removed

The MSBuild solution and project files, Win32 resource scripts and generated resource caches SHALL no longer define the build. Developer documentation SHALL describe the CMake/vcpkg workflow.

#### Scenario: Opening the old solution

- **WHEN** a developer looks for the previous solution or project files
- **THEN** they are absent and the documentation points to the CMake presets and build commands

#### Scenario: Documented workflow

- **WHEN** a new developer follows the README build section on a clean Windows machine
- **THEN** they can configure, build and run tests using the documented commands

### Requirement: Native Linux i386 configuration

The build SHALL provide Linux i386 configure, build and test presets using the vcpkg `x86-linux` triplet and a 32-bit toolchain. Configuring on Linux SHALL NOT require a Windows toolchain, Wine, or a Visual Studio generator. The existing Windows presets SHALL remain available.

#### Scenario: Clean Linux configure

- **GIVEN** a Linux host with CMake, Ninja or Make, 32-bit multilib support and a bootstrapped vcpkg checkout
- **WHEN** the documented Linux configure preset runs on a clean checkout
- **THEN** dependencies resolve from the pinned manifest and the generated build targets i386 without a Windows toolchain

#### Scenario: Build Linux servers

- **WHEN** the Linux Release preset is built
- **THEN** the game server, DB server and test executables are produced

#### Scenario: Windows presets remain available

- **WHEN** a developer configures an existing Windows x86 preset
- **THEN** the previous Windows workflow still succeeds

### Requirement: Native Linux x86_64 configuration

The build SHALL provide Linux x86_64 configure, build and test presets using the
vcpkg `x64-linux` triplet. Configuring on Linux x86_64 SHALL NOT require a
Windows toolchain, Wine or a Visual Studio generator. The existing Windows x86,
Windows x64 and Linux i386 presets SHALL remain available. Dependencies SHALL
resolve from the pinned manifest including asio, Catch2, libpq and tomlplusplus.

#### Scenario: Clean Linux x64 configure

- **GIVEN** a Linux x86_64 host with CMake, Ninja and vcpkg available
- **WHEN** the `linux-x64-debug` or `linux-x64-release` configure preset runs on a clean checkout
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the pinned manifest and build files are generated without a Windows toolchain

#### Scenario: Build Linux x64 servers

- **WHEN** the Linux x86_64 Release preset is built
- **THEN** the game server, DB server and test executables are produced

#### Scenario: Link Linux x64 targets

- **WHEN** the Linux x86_64 build links
- **THEN** `libpq_probe`, `bcrypt_probe`, both servers and `w2pp_tests` link successfully against the x64 triplet

#### Scenario: Existing presets remain available

- **WHEN** a developer configures an existing Windows x86, Windows x64 or Linux i386 preset
- **THEN** the previous workflow still succeeds

### Requirement: Native Windows x64 configuration

The build SHALL provide Windows x64 configure, build and test presets using the
Visual Studio 2022 x64 generator and the vcpkg `x64-windows` triplet. The
existing Windows x86 presets SHALL remain available. A Windows x64 build SHALL
NOT overwrite the Windows x86 release tree unless the operator explicitly sets
`W2PP_RELEASE_ROOT`.

#### Scenario: Clean Windows x64 configure

- **GIVEN** a Windows host with Visual Studio 2022, CMake and vcpkg available
- **WHEN** the `x64-debug` or `x64-release` configure preset runs on a clean checkout
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the pinned manifest and the x64 build files are generated

#### Scenario: Build Windows x64 servers

- **WHEN** the Windows x64 Release preset is built
- **THEN** the game server, DB server and test executables are produced for x64

#### Scenario: Link Windows x64 targets

- **WHEN** the Windows x64 build links
- **THEN** `libpq_probe`, `bcrypt_probe`, both servers and `w2pp_tests` link successfully against the `x64-windows` triplet

#### Scenario: Windows x86 release tree is preserved

- **GIVEN** an existing `../release/TMSRV/run` and `../release/DBSRV/run` populated by the x86 build
- **WHEN** a developer builds the Windows x64 preset without setting `W2PP_RELEASE_ROOT`
- **THEN** the x86 executables and PDBs are left untouched and the x64 binaries stay in the build tree

#### Scenario: Explicit x64 release copy

- **WHEN** a developer configures the Windows x64 preset with an explicit `W2PP_RELEASE_ROOT`
- **THEN** the x64 executables and their PDBs are copied to that root

#### Scenario: Windows x86 presets remain available

- **WHEN** a developer configures the existing `x86-debug` or `x86-release` preset
- **THEN** the previous Win32 x86 workflow still succeeds
