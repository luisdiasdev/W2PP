# build/ci-validation Specification

## Purpose

Keeps every supported build host and configuration continuously verified by hosted CI, so configure, build and the non-integration test suite cannot regress unnoticed between developer machines.

## Requirements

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

### Requirement: Non-integration test gate

Each job SHALL run the CTest suite with the integration label excluded and SHALL fail the job when any selected test fails. The unit tests and the static platform-dependency check SHALL be part of the gate; the port- and timing-sensitive integration harnesses SHALL remain outside it.

#### Scenario: Unit tests pass

- **WHEN** a job runs the filtered test command after a successful build
- **THEN** the Catch2 unit tests execute and a zero exit status is required for the job to pass

#### Scenario: Static checks run

- **WHEN** a job runs the filtered test command
- **THEN** the platform-dependency check is selected on both hosts and its failure fails the job

#### Scenario: Integration harnesses are excluded

- **WHEN** a job runs the filtered test command
- **THEN** tests labelled `integration` are not executed, so no server processes or fixed ports are required

#### Scenario: A selected test fails

- **WHEN** any non-integration test returns a non-zero status
- **THEN** the job reports the failing test output and the workflow concludes with a failure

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

### Requirement: Hermetic and reusable runs

CI SHALL keep each job inside the checked-out workspace, SHALL grant the workflow read-only repository access, and SHALL cache only resolved dependency build outputs keyed by the manifest and triplet. A cache miss SHALL still produce a passing run.

#### Scenario: Cold cache

- **GIVEN** no cached dependency artifacts
- **WHEN** a job runs
- **THEN** dependencies build from source and the job can still pass

#### Scenario: Warm cache

- **WHEN** a job restores a cache created from the same manifest and triplet
- **THEN** the configure step reuses the cached dependency binaries and the resolved versions match the pinned manifest

#### Scenario: No repository writes

- **WHEN** any job runs
- **THEN** the workflow uses read-only repository permissions and the build does not write outside the workspace

### Requirement: Documented reproduction

The project documentation SHALL describe what CI validates, the host and configuration matrix, and the local commands that reproduce each job.

#### Scenario: Developer reproduces a CI job

- **WHEN** a developer follows the documented commands for one host and configuration
- **THEN** they run the same configure, build and filtered test commands as the corresponding CI job

### Requirement: Documented DB reproduction

The CI documentation SHALL name the PostgreSQL step, the `db` label and the local command that reproduces it.

#### Scenario: Developer reproduces the DB job

- **WHEN** a developer follows the documented local command
- **THEN** it runs the same `ctest -L db` suite on the current preset with the Compose stack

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

### Requirement: Validation runs publish nothing

A validation run SHALL configure, build and test only. It SHALL use read-only
repository permissions, require no repository secrets, publish no release or
artifact and deploy to no host.

#### Scenario: Pull request from a fork

- **WHEN** a pull request from a fork runs the workflow
- **THEN** it completes with read-only access and no secrets, and nothing is published

#### Scenario: Branch push or manual dispatch

- **WHEN** a commit is pushed to the default branch or a maintainer triggers the workflow manually
- **THEN** the full build and test matrix runs and no release or artifact is created

#### Scenario: Successful validation

- **WHEN** every job passes
- **THEN** no artifacts are published and no deployment step executes

### Requirement: Release publishing on version tags

A push of a version tag SHALL build the packaged Release configuration for Linux
x86_64 with the same configure and build commands the validation jobs use, run
the test suite, and publish the release archive and its checksum to a GitHub
Release for that tag. A tag carrying a pre-release suffix (`v<version>-rc1`)
SHALL be validated against the same project version and published as a GitHub
pre-release.

#### Scenario: Version tag is pushed

- **WHEN** a tag matching the documented version pattern is pushed
- **THEN** the release job builds and packages the Linux x86_64 Release configuration, runs the non-integration test suite, and attaches the archive and checksum to the release for that tag

#### Scenario: Test failure blocks publishing

- **WHEN** the release job's test step fails
- **THEN** the job fails and no archive is attached to the release

#### Scenario: Privilege scoping

- **WHEN** the workflow files are inspected
- **THEN** only the tag-triggered release job requests write access to release assets, and every validation job keeps read-only permissions

#### Scenario: Pre-release tag

- **WHEN** a tag with a pre-release suffix such as `v1.0.0-rc1` is pushed and its base version matches the project version
- **THEN** the archive and checksum are attached to a GitHub pre-release for that tag

#### Scenario: Checksum published

- **WHEN** the release is published
- **THEN** a checksum file for the archive is published next to it so an operator can verify a download before installing

### Requirement: CI never deploys to a host

The workflow SHALL NOT connect to, install on, restart or otherwise operate a
deployed game or database server.

#### Scenario: Deployment is manual

- **WHEN** a release is published
- **THEN** the workflow stops at the published asset and the operator performs the installation described in the deployment documentation
