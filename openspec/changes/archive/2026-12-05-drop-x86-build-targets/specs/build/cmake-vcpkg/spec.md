# Spec Delta

## MODIFIED Requirements

### Requirement: Pinned dependency manifest

Third-party dependencies SHALL be declared in a vcpkg manifest with a pinned
baseline. A clean checkout SHALL resolve the same dependency versions without
relying on machine-global installs or floating SDK selections. The manifest
SHALL include the PostgreSQL client library and the BCrypt implementation used
by the DB server, and every dependency SHALL remain available for both
supported targets: Windows x64 and Linux x86_64.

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

### Requirement: Consistent runtime library linkage

On Windows, Debug builds SHALL link the debug CRT and Release builds SHALL link
the release CRT, and no Release artifact SHALL import debug runtime libraries.
On Linux, each configuration SHALL use the toolchain's system C++ runtime
consistently across all targets.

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

### Requirement: Native Linux x86_64 configuration

The build SHALL provide Linux x86_64 configure, build and test presets using the
vcpkg `x64-linux` triplet. Configuring on Linux x86_64 SHALL NOT require a
Windows toolchain, Wine, a Visual Studio generator or 32-bit multilib packages.
Dependencies SHALL resolve from the pinned manifest including asio, Catch2,
libpq and tomlplusplus.

#### Scenario: Clean Linux x64 configure

- **GIVEN** a Linux x86_64 host with CMake, Ninja and vcpkg available
- **WHEN** the `linux-x64-debug` or `linux-x64-release` configure preset runs on a clean checkout
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the pinned manifest and build files are generated without a Windows toolchain or multilib packages

#### Scenario: Build Linux x64 servers

- **WHEN** the Linux x86_64 Release preset is built
- **THEN** the game server, DB server and test executables are produced

#### Scenario: Link Linux x64 targets

- **WHEN** the Linux x86_64 build links
- **THEN** `libpq_probe`, `bcrypt_probe`, both servers and `w2pp_tests` link successfully against the x64 triplet

#### Scenario: Existing presets remain available

- **WHEN** a developer configures an existing `linux-x64-debug`, `linux-x64-release`, `windows-x64-debug` or `windows-x64-release` preset
- **THEN** the previous workflow still succeeds

## ADDED Requirements

### Requirement: CMake build targets for the x64 matrix

The build SHALL define a shared core library plus separate game-server,
DB-server and test executables. All targets SHALL build for Windows x64 and
Linux x86_64, and SHALL be configurable in Debug and Release. Unsupported
platforms and architectures, including 32-bit x86 toolchains, SHALL fail
configure with a clear message.

#### Scenario: Build both servers

- **WHEN** the build is run for a supported target and configuration
- **THEN** the game server and DB server executables are produced with the shared core linked

#### Scenario: Build tests

- **WHEN** the test target is built
- **THEN** a test executable is produced and registered with CTest

#### Scenario: Unsupported architecture

- **WHEN** a configuration other than a supported x64 target is requested
- **THEN** configure fails with a clear message rather than silently producing a mismatched binary

#### Scenario: Unsupported Windows architecture

- **WHEN** a Windows configuration other than Windows x64 is requested
- **THEN** configure fails with a clear message naming the `windows-x64-*` presets

#### Scenario: Unsupported Linux architecture

- **WHEN** a Linux configuration other than x86_64 is requested
- **THEN** configure fails with a clear message naming the `linux-x64-*` presets

#### Scenario: Unsupported platform

- **WHEN** configure runs on a platform other than Windows or Linux
- **THEN** configure fails with a clear message naming the supported targets

#### Scenario: 32-bit toolchain is rejected

- **GIVEN** a Windows Win32 or a Linux `-m32` toolchain
- **WHEN** configure runs
- **THEN** it fails naming the remaining Windows x64 and Linux x86_64 presets instead of building a 32-bit binary

### Requirement: Frozen Win32 x86 record layout

On Windows x64 and Linux x86_64 the build SHALL preserve the 12-byte wire
header and the historical Win32 x86 account, character, capsule and
selected-character record sizes and field offsets. Layout-sensitive records
SHALL use fixed-width integer fields and SHALL NOT depend on pointer width, the
platform width of `long`, or the LLP64/LP64 data model, and the C++ standard
and default struct packing SHALL be selected explicitly.

#### Scenario: Structure size check

- **WHEN** the build compiles the protocol and persistence structures on Windows x64 or Linux x86_64
- **THEN** a compile-time size check confirms the expected header and record sizes

#### Scenario: Reference layout is preserved

- **WHEN** the guarded structures are compiled on either supported target
- **THEN** the header and the account, character, capsule and selected-character record sizes and field offsets equal the historical Win32 x86 values

#### Scenario: LP64 toolset

- **WHEN** the Linux x86_64 toolchain compiles a guarded record
- **THEN** its size and on-disk byte layout match the Win32 x86 reference

#### Scenario: LLP64 toolset

- **WHEN** the Windows x64 toolchain compiles a guarded record
- **THEN** its size and on-disk byte layout match the Win32 x86 reference

#### Scenario: Pointer-width independence

- **WHEN** a guarded record is reviewed for pointer-width dependence
- **THEN** its layout does not rely on a 32-bit build being available for comparison, because no field uses a pointer-sized or platform-width type

#### Scenario: Toolset change

- **WHEN** a newer compiler is installed on a supported build machine
- **THEN** the project still selects the intended language standard, alignment and packing rather than silently changing layout

### Requirement: Automated test execution on the x64 targets

The project SHALL expose a single test command per supported target that runs
the transport codec, platform, host and SQL-layer tests without requiring live
game clients, external servers or content files. SQL-layer integration tests
SHALL provision their own PostgreSQL instance from a repository-managed Compose
definition and SHALL use a throwaway database. Windows x64 SHALL retain its
integration harnesses and Linux x86_64 SHALL provide the equivalent POSIX smoke
test.

#### Scenario: Codec regression

- **WHEN** the test suite runs
- **THEN** handshake, framing, obfuscation round-trip, checksum and size-window cases are exercised and any mismatch fails the run

#### Scenario: Loopback transport

- **WHEN** the integration test runs
- **THEN** a listener and client exchange a valid frame over the loopback interface and the decoded payload matches

#### Scenario: Linux x86_64 test command

- **WHEN** the `linux-x64-debug` or `linux-x64-release` test preset runs
- **THEN** the unit tests and `posix-smoke` execute and any failure fails the run

#### Scenario: Windows x64 test command

- **WHEN** the `windows-x64-debug` or `windows-x64-release` test preset runs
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

### Requirement: Native Windows x64 presets

The build SHALL provide Windows x64 configure, build and test presets using the
Visual Studio 2022 x64 generator and the vcpkg `x64-windows` triplet. A Windows
x64 build SHALL NOT write outside its build tree unless the operator explicitly
sets `W2PP_RELEASE_ROOT`.

#### Scenario: Clean Windows x64 configure

- **GIVEN** a Windows host with Visual Studio 2022, CMake and vcpkg available
- **WHEN** the `windows-x64-debug` or `windows-x64-release` configure preset runs on a clean checkout
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the pinned manifest and the x64 build files are generated

#### Scenario: Build Windows x64 servers

- **WHEN** the Windows x64 Release preset is built
- **THEN** the game server, DB server and test executables are produced for x64

#### Scenario: Link Windows x64 targets

- **WHEN** the Windows x64 build links
- **THEN** `libpq_probe`, `bcrypt_probe`, both servers and `w2pp_tests` link successfully against the `x64-windows` triplet

#### Scenario: No default release copy

- **GIVEN** an existing `../release` tree populated by earlier builds
- **WHEN** a developer builds the Windows x64 preset without setting `W2PP_RELEASE_ROOT`
- **THEN** the release tree is left untouched and the x64 binaries stay in the build tree

### Requirement: Platform-explicit preset names

The project SHALL expose exactly four configure, build and test presets whose
names state the platform and architecture: `windows-x64-debug`,
`windows-x64-release`, `linux-x64-debug` and `linux-x64-release`. Preset names
that omit the platform, and presets for the removed 32-bit targets, SHALL NOT
be provided.

#### Scenario: Windows preset names

- **WHEN** a developer lists the presets on Windows
- **THEN** `windows-x64-debug` and `windows-x64-release` are available and no preset without the `windows-` platform prefix exists

#### Scenario: Linux preset names

- **WHEN** a developer lists the presets on Linux
- **THEN** `linux-x64-debug` and `linux-x64-release` are available

#### Scenario: Removed preset name

- **WHEN** a developer configures `x86-debug`, `x86-release`, `x64-debug`, `linux-x86-debug` or `linux-x86-release`
- **THEN** CMake reports that the preset is unknown and the documented preset list names the supported ones

#### Scenario: Build directory naming

- **WHEN** the Windows x64 or Linux x86_64 preset is configured
- **THEN** the build tree is `build/windows-x64-<config>` or `build/linux-x64-<config>` respectively

### Requirement: Opt-in legacy release tree copy

No preset SHALL copy build output into a release tree by default: the cache
variable `W2PP_RELEASE_ROOT` SHALL default to empty on every target. When an
operator configures an explicit path, the built server executables, and the
Debug PDB when the configuration emits one, SHALL be copied to
`<root>/TMSRV/run` and `<root>/DBSRV/run`.

#### Scenario: Explicit release root

- **WHEN** a developer configures a preset with `-DW2PP_RELEASE_ROOT=<path>`
- **THEN** `tmsrv` and `dbsrv` are copied to `<path>/TMSRV/run` and `<path>/DBSRV/run`, together with their PDBs when the configuration emits them

#### Scenario: Copy disabled explicitly

- **WHEN** a developer configures with `-DW2PP_RELEASE_ROOT=`
- **THEN** no post-build copy step is registered

#### Scenario: Default build

- **WHEN** a developer configures and builds any preset without setting `W2PP_RELEASE_ROOT`
- **THEN** the executables stay in the build directory and no release tree is written

## REMOVED Requirements

### Requirement: CMake build targets

**Reason**: The requirement enumerated four targets and asserted that the
Windows x86 and Linux i386 presets stay available; both presets are removed, so
it is replaced by "CMake build targets for the x64 matrix".

**Migration**: Use `windows-x64-debug`/`windows-x64-release` and
`linux-x64-debug`/`linux-x64-release`. Configure still rejects unsupported
platforms and architectures, now naming the x64 presets.

### Requirement: Preserved source and ABI assumptions

**Reason**: The requirement named the Linux i386 alignment and `time_t` flags
as part of the ABI contract; with i386 removed the contract covers only the two
x64 targets and is restated by "Frozen Win32 x86 record layout".

**Migration**: No action for x64 builds; `Code/AbiGuards.h` keeps pinning the
same sizes and field offsets, and the i386-only compile flags are deleted.

### Requirement: Automated test execution

**Reason**: The requirement listed an i386 test command and separate Windows
x86/x64 and Linux i386/x86_64 scenarios; it is replaced by "Automated test
execution on the x64 targets".

**Migration**: Run `ctest --preset windows-x64-<config>` or
`ctest --preset linux-x64-<config>`; the labels and test names are unchanged.

### Requirement: Native Windows x64 configuration

**Reason**: The requirement promised that the Windows x86 presets stay
available and that the x86 release tree is never overwritten; both statements
no longer apply once x86 is removed. It is replaced by "Native Windows x64
presets" and "Opt-in legacy release tree copy".

**Migration**: Use `windows-x64-debug`/`windows-x64-release`; pass
`-DW2PP_RELEASE_ROOT=<path>` explicitly when a release-tree copy is wanted.

### Requirement: Native Linux i386 configuration

**Reason**: Linux i386 is no longer a supported target; the project builds
Windows x64 and Linux x86_64 only.

**Migration**: Use `linux-x64-debug` and `linux-x64-release` with the native
x86_64 toolchain and the `x64-linux` triplet. No 32-bit multilib packages or
`-m32` flags are needed, and existing `build/linux-x86-*` trees are stale.
