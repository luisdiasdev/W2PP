# Spec Delta

## MODIFIED Requirements

### Requirement: Supported matrix validation

Hosted CI SHALL validate the full supported build matrix: Windows x64 and Linux
x86_64, each in Debug and Release, using the project's documented CMake
presets. Every combination SHALL run as its own job so one failing host or
configuration does not hide the result of another.

#### Scenario: Pull request runs every combination

- **WHEN** a pull request is opened or updated
- **THEN** a Windows x64 Debug job, a Windows x64 Release job, a Linux x86_64 Debug job and a Linux x86_64 Release job each configure, build and run their tests

#### Scenario: One configuration fails

- **WHEN** any single job fails to configure or build
- **THEN** the workflow concludes with a failure while the remaining jobs still run to completion, and the failed job's log identifies the host and configuration

#### Scenario: Default branch is validated

- **WHEN** a commit is pushed to the default branch
- **THEN** the same four combinations are validated

#### Scenario: Manual validation

- **WHEN** a maintainer triggers the workflow manually
- **THEN** the same four combinations are validated and reported

#### Scenario: No 32-bit job exists

- **WHEN** the workflow matrix is inspected
- **THEN** it contains no Windows x86 or Linux i386 job, preset or triplet

### Requirement: Pinned dependency resolution

CI SHALL resolve third-party dependencies through the vcpkg manifest and its
pinned baseline, using the platform triplet selected by the documented presets.
CI SHALL NOT rely on machine-global dependency installs or floating versions.

#### Scenario: Clean runner resolves the manifest

- **GIVEN** a runner with an empty vcpkg package cache
- **WHEN** a job configures the project
- **THEN** asio, Catch2, libpq and tomlplusplus resolve from the pinned manifest and the configure step succeeds

#### Scenario: Triplet selection

- **WHEN** the Windows x64 and Linux x86_64 jobs configure
- **THEN** dependencies are built for the `x64-windows` and `x64-linux` triplets respectively, and the project targets match the selected architecture

#### Scenario: Manifest change

- **WHEN** the dependency manifest or its baseline changes
- **THEN** subsequent jobs resolve the new pinned versions instead of reusing incompatible cached binaries

### Requirement: PostgreSQL integration gate

Hosted CI SHALL run the PostgreSQL-labelled test suite on the Linux x86_64
Debug job for every pull request, default-branch push and manual run. The suite
SHALL use the repository's Compose test stack and pinned PostgreSQL image,
SHALL need no external database or repository secret, and SHALL fail the job
when any selected test fails. The existing non-integration gate SHALL remain in
place for every matrix job.

#### Scenario: Pull request runs the DB suite

- **WHEN** a pull request is opened or updated
- **THEN** the Linux x86_64 Debug job builds, runs the non-integration suite and then runs `ctest -L db`

#### Scenario: DB test failure fails the job

- **GIVEN** a PostgreSQL test that returns a non-zero status
- **WHEN** the DB step runs
- **THEN** the job reports the failing test output and the workflow concludes with a failure

#### Scenario: Compose stack is self-contained

- **GIVEN** a clean Linux runner with Docker
- **WHEN** the DB step starts
- **THEN** the Compose runner starts the pinned PostgreSQL container, waits for health, runs the tests and removes the containers and volumes

#### Scenario: Missing container runtime

- **GIVEN** a runner without a reachable Docker daemon
- **WHEN** the DB preflight runs
- **THEN** the job fails with a diagnostic naming Docker/Compose as the prerequisite instead of reporting a false test failure

#### Scenario: Fork pull request

- **WHEN** a pull request from a fork runs the workflow
- **THEN** the DB step uses only the local Compose stack and requires no secrets or repository write access

### Requirement: Windows x64 job prerequisites

Windows x64 jobs SHALL use the runner's Visual Studio 2022 x64 toolchain and the
`x64-windows` vcpkg triplet. They SHALL NOT require additional system packages
and SHALL run the non-integration test gate, including the PowerShell
integration harnesses.

#### Scenario: Clean Windows x64 runner

- **GIVEN** a Windows runner with Visual Studio 2022 and CMake
- **WHEN** a Windows x64 job prepares the environment
- **THEN** the x64 toolchain and vcpkg checkout are available without extra installs

#### Scenario: Windows x64 configure and test

- **WHEN** the `windows-x64-debug` and `windows-x64-release` jobs run
- **THEN** each configures with `x64-windows`, builds every target and runs the non-integration CTest gate

#### Scenario: Windows x64 harnesses

- **WHEN** the Windows x64 jobs run their Windows-labelled integration harnesses
- **THEN** the harnesses use the x64 executables and fail the job on a non-zero status

### Requirement: Linux x86_64 job prerequisites

Linux x86_64 jobs SHALL use the runner's native x86_64 compiler and Ninja, and
SHALL NOT require 32-bit multilib packages or a `-m32` capability probe. They
SHALL configure with the `x64-linux` triplet and run the non-integration test
gate.

#### Scenario: Clean Linux x86_64 runner

- **GIVEN** a Linux x86_64 runner with the native compiler and CMake
- **WHEN** a Linux x86_64 job prepares the environment
- **THEN** Ninja is installed and no 32-bit multilib package or compiler probe is required

#### Scenario: Linux x86_64 configure and test

- **WHEN** the `linux-x64-debug` and `linux-x64-release` jobs run
- **THEN** each configures with `x64-linux`, builds every target and runs the non-integration CTest gate

#### Scenario: Architecture-specific cache

- **WHEN** the dependency archive cache is restored by the Linux x86_64 and Windows x64 jobs
- **THEN** each job uses an entry keyed by its own triplet and does not reuse binaries built for another platform

## REMOVED Requirements

### Requirement: Linux 32-bit prerequisites

**Reason**: The Linux i386 jobs no longer exist, so the multilib installation
step and the `-m32` capability probe have nothing left to prepare.

**Migration**: Nothing to do for x64 jobs; the Linux x86_64 prerequisite step
installs only Ninja. A retained i386 build configuration outside CI will fail
configure with the actionable message that names the supported presets.
