# Spec Delta

## MODIFIED Requirements

### Requirement: Supported matrix validation

Hosted CI SHALL validate the full supported build matrix: Windows x86, Windows
x64, Linux i386 and Linux x86_64, each in Debug and Release, using the
project's documented CMake presets. Every combination SHALL run as its own job
so one failing host or configuration does not hide the result of another.

#### Scenario: Pull request runs every combination

- **WHEN** a pull request is opened or updated
- **THEN** a Windows x86 Debug job, a Windows x86 Release job, a Windows x64 Debug job, a Windows x64 Release job, a Linux i386 Debug job, a Linux i386 Release job, a Linux x86_64 Debug job and a Linux x86_64 Release job each configure, build and run their tests

#### Scenario: One configuration fails

- **WHEN** any single job fails to configure or build
- **THEN** the workflow concludes with a failure while the remaining jobs still run to completion, and the failed job's log identifies the host and configuration

#### Scenario: Default branch is validated

- **WHEN** a commit is pushed to the default branch
- **THEN** the same eight combinations are validated

#### Scenario: Manual validation

- **WHEN** a maintainer triggers the workflow manually
- **THEN** the same eight combinations are validated and reported

### Requirement: Pinned dependency resolution

CI SHALL resolve third-party dependencies through the vcpkg manifest and its
pinned baseline, using the platform triplet selected by the documented presets.
CI SHALL NOT rely on machine-global dependency installs or floating versions.

#### Scenario: Clean runner resolves the manifest

- **GIVEN** a runner with an empty vcpkg package cache
- **WHEN** a job configures the project
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the pinned manifest and the configure step succeeds

#### Scenario: Triplet selection

- **WHEN** the Windows x86, Windows x64, Linux i386 and Linux x86_64 jobs configure
- **THEN** dependencies are built for the `x86-windows`, `x64-windows`, `x86-linux` and `x64-linux` triplets respectively, and the project targets match the selected architecture

#### Scenario: Manifest change

- **WHEN** the dependency manifest or its baseline changes
- **THEN** subsequent jobs resolve the new pinned versions instead of reusing incompatible cached binaries

### Requirement: Linux 32-bit prerequisites

The Linux i386 jobs SHALL install the 32-bit multilib C and C++ runtime and
development packages before configuring, and SHALL surface the project's
existing configure diagnostic when the toolchain cannot produce a 32-bit binary
with 64-bit `time_t`.

#### Scenario: Clean Linux runner

- **GIVEN** a fresh Linux runner without 32-bit development headers
- **WHEN** a Linux i386 job prepares the environment
- **THEN** the multilib packages are installed and the i386 configure completes

#### Scenario: Missing multilib support

- **WHEN** the 32-bit toolchain is unavailable despite the setup step
- **THEN** configure fails with the documented message naming the required multilib packages and 64-bit `time_t` requirement

## ADDED Requirements

### Requirement: Windows x64 job prerequisites

Windows x64 jobs SHALL use the runner's Visual Studio 2022 x64 toolchain and the
`x64-windows` vcpkg triplet. They SHALL NOT require additional system packages
and SHALL run the same non-integration test gate as the Windows x86 jobs,
including the PowerShell integration harnesses.

#### Scenario: Clean Windows x64 runner

- **GIVEN** a Windows runner with Visual Studio 2022 and CMake
- **WHEN** a Windows x64 job prepares the environment
- **THEN** the x64 toolchain and vcpkg checkout are available without extra installs

#### Scenario: Windows x64 configure and test

- **WHEN** the `x64-debug` and `x64-release` jobs run
- **THEN** each configures with `x64-windows`, builds every target and runs the non-integration CTest gate

#### Scenario: Windows x64 harnesses

- **WHEN** the Windows x64 jobs run their Windows-labelled integration harnesses
- **THEN** the harnesses use the x64 executables and fail the job on a non-zero status

### Requirement: Linux x86_64 job prerequisites

Linux x86_64 jobs SHALL use the runner's native x86_64 compiler and Ninja, and
SHALL NOT require the i386 multilib packages. They SHALL configure with the
`x64-linux` triplet and run the same non-integration test gate as the other
Linux jobs.

#### Scenario: Clean Linux x86_64 runner

- **GIVEN** a Linux x86_64 runner with the native compiler and CMake
- **WHEN** an x64 job prepares the environment
- **THEN** Ninja is available and no 32-bit multilib package is required

#### Scenario: Linux x86_64 configure and test

- **WHEN** the `linux-x64-debug` and `linux-x64-release` jobs run
- **THEN** each configures with `x64-linux`, builds every target and runs the non-integration CTest gate

#### Scenario: Architecture-specific cache

- **WHEN** the x86 and x64 Linux jobs restore the vcpkg archive cache
- **THEN** each job uses an entry keyed by its own triplet and does not reuse binaries built for the other architecture
