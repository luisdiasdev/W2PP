# Spec Delta

## MODIFIED Requirements

### Requirement: CMake build targets

The build SHALL define a shared core library plus separate game-server, DB-server and test executables. All targets SHALL build for Windows x86, Linux i386 and Linux x86_64, and SHALL be configurable in Debug and Release. Unsupported platforms and architectures SHALL fail configure with a clear message.

#### Scenario: Build both servers

- **WHEN** the build is run for a supported target and configuration
- **THEN** the game server and DB server executables are produced with the shared core linked

#### Scenario: Build tests

- **WHEN** the test target is built
- **THEN** a test executable is produced and registered with CTest

#### Scenario: Unsupported architecture

- **WHEN** a configuration other than a supported target architecture is requested
- **THEN** configure fails with a clear message rather than silently producing a mismatched binary

#### Scenario: Unsupported Windows architecture

- **WHEN** a Windows configuration other than Win32 x86 is requested
- **THEN** configure fails with a clear message rather than silently producing a mismatched binary

#### Scenario: Unsupported Linux architecture

- **WHEN** a Linux configuration other than i386 or x86_64 is requested
- **THEN** configure fails with a clear message

#### Scenario: Unsupported platform

- **WHEN** configure runs on a platform other than Windows or Linux
- **THEN** configure fails with a clear message naming the supported targets

#### Scenario: Existing Linux i386 preset remains available

- **GIVEN** a developer configures the existing `linux-x86-debug` or `linux-x86-release` preset
- **WHEN** the build runs
- **THEN** the i386 targets are produced with the existing ABI flags

### Requirement: Consistent runtime library linkage

On Windows, Debug builds SHALL link the debug CRT and Release builds SHALL link the release CRT, and no Release artifact SHALL import debug runtime libraries. On Linux, each configuration SHALL use the toolchain's system C++ runtime consistently across all targets.

#### Scenario: Release binary inspection

- **WHEN** a Windows Release executable's imports are inspected
- **THEN** only release runtime libraries appear and no debug runtime DLL is required

#### Scenario: Mixed configuration link

- **WHEN** targets are built in the same configuration
- **THEN** all targets in that configuration use the matching runtime library

#### Scenario: Linux runtime selection

- **WHEN** Linux targets are linked in Debug or Release
- **THEN** every target uses the same system C++ runtime and no debug CRT is required

### Requirement: Preserved source and ABI assumptions

The build SHALL preserve the 12-byte wire header and the existing account, character, capsule and selected-character record sizes and field offsets on every supported target. Layout-sensitive records SHALL use fixed-width integer fields and SHALL NOT depend on pointer width or the platform width of `long`. The C++ standard and default struct packing SHALL be selected explicitly. On Linux i386, the build SHALL explicitly select the `long long`/`double` alignment and `time_t` width that match the Win32 x86 ABI.

#### Scenario: Structure size check

- **WHEN** the build compiles the protocol and persistence structures on Windows x86, Linux i386 or Linux x86_64
- **THEN** a compile-time size check confirms the expected header and record sizes

#### Scenario: Win32-compatible Linux layout

- **WHEN** the Linux i386 target compiles the guarded structures
- **THEN** the header and account, character, capsule and selected-character record sizes and field offsets match the Win32 x86 values

#### Scenario: LP64 toolset

- **WHEN** the Linux x86_64 toolchain compiles a guarded record
- **THEN** its size and on-disk byte layout match the Windows x86 build

#### Scenario: Pointer-width independence

- **WHEN** the same guarded record is compiled for a 32-bit and a 64-bit target
- **THEN** its size and layout do not depend on the pointer width or the platform width of `long`

#### Scenario: Toolset change

- **WHEN** a newer compiler is installed on a supported build machine
- **THEN** the project still selects the intended language standard, alignment and packing rather than silently changing layout

### Requirement: Automated test execution

The project SHALL expose a single test command per supported target that runs the transport codec, platform, host and SQL-layer tests without requiring live game clients, external servers or content files. SQL-layer integration tests SHALL provision their own PostgreSQL instance from a repository-managed Compose definition and SHALL use a throwaway database. Windows SHALL retain its integration harnesses and Linux SHALL provide an equivalent POSIX smoke test.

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

## ADDED Requirements

### Requirement: Native Linux x86_64 configuration

The build SHALL provide Linux x86_64 configure, build and test presets using the vcpkg `x64-linux` triplet. Configuring on Linux x86_64 SHALL NOT require a Windows toolchain, Wine or a Visual Studio generator. The existing Windows x86 and Linux i386 presets SHALL remain available. Dependencies SHALL resolve from the pinned manifest including asio, Catch2 and libpq.

#### Scenario: Clean Linux x64 configure

- **GIVEN** a Linux x86_64 host with CMake, Ninja and vcpkg available
- **WHEN** the `linux-x64-debug` or `linux-x64-release` configure preset runs on a clean checkout
- **THEN** asio, Catch2 and libpq resolve from the pinned manifest and build files are generated without a Windows toolchain

#### Scenario: Build Linux x64 servers

- **WHEN** the Linux x86_64 Release preset is built
- **THEN** the game server, DB server and test executables are produced

#### Scenario: Link Linux x64 targets

- **WHEN** the Linux x86_64 build links
- **THEN** `libpq_probe`, `bcrypt_probe`, both servers and `w2pp_tests` link successfully against the x64 triplet

#### Scenario: Windows presets remain available

- **WHEN** a developer configures the existing Windows x86 preset
- **THEN** the previous Windows workflow still succeeds

#### Scenario: Linux i386 presets remain available

- **WHEN** a developer configures the existing Linux i386 preset
- **THEN** the previous 32-bit Linux workflow still succeeds
