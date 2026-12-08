# Spec Delta

## MODIFIED Requirements

### Requirement: Native Windows x64 presets

The build SHALL provide Windows x64 configure, build and test presets using the
Visual Studio 2022 x64 generator and the vcpkg `x64-windows` triplet. A Windows
x64 build SHALL NOT write outside its build tree; producing a runnable tree is a
separate, explicit install step.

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

- **GIVEN** an existing runtime tree outside the build directory
- **WHEN** any preset is configured and built
- **THEN** that tree is left untouched, the x64 binaries stay in the build tree, and no post-build copy step is registered

### Requirement: Install rules for the runtime payload

The project SHALL provide install rules that place every executable, the sample
settings document and the service definitions into a prefix with the runtime
layout the servers expect — servers and operator CLIs under `<prefix>/bin`, the
sample settings document and version file under `<prefix>/share`, service
definitions under `<prefix>/systemd` — so a single install command produces a
runnable payload without the build tree. The install rules SHALL NOT create or
install operator-owned state.

#### Scenario: Installing a Release build

- **WHEN** a Linux x86_64 Release build is installed to a prefix
- **THEN** `tmsrv`, `dbsrv` and the operator CLIs are installed under `<prefix>/bin`, and the sample settings document, the version file, the service definitions and the installer script are included

#### Scenario: No operator-owned state is installed

- **WHEN** the installed payload is inspected
- **THEN** it contains no `settings.toml`, runtime-overrides file, database dump, credential, content pack or log file, and no directory under the prefix is created to hold them

#### Scenario: Install from the build tree

- **WHEN** the installed payload is inspected
- **THEN** it contains no object files, test executables, build metadata or absolute build-directory paths, and no file references the directory the build ran in

#### Scenario: Windows build unchanged

- **WHEN** a Windows x64 preset is configured and built
- **THEN** no Linux-only packaging step runs, the build writes only inside its build tree, and an installed payload produced with `cmake --install` uses the same `bin`/`share` layout

## REMOVED Requirements

### Requirement: Opt-in legacy release tree copy

**Reason**: The post-build copy duplicated the install layout behind a cache
variable and only existed to refresh a legacy tree that this change removes. Two
descriptions of one layout drift, and the copy wrote outside the build tree on a
default configure.

**Migration**: Configure, build, then run `cmake --install <build-dir>
--prefix <root>` to produce a tree. `-DW2PP_RELEASE_ROOT=<path>` is no longer
recognized; remove it from local scripts and launch configurations. The runtime
tree it used to populate is replaced by the layout described in
`deploy/linux-service` and `host/headless-runtime`.
