# Spec Delta

## ADDED Requirements

### Requirement: PostgreSQL integration gate

Hosted CI SHALL run the PostgreSQL-labelled test suite on the Linux i386 Debug job for every pull request, default-branch push and manual run. The suite SHALL use the repository's Compose test stack and pinned PostgreSQL image, SHALL need no external database or repository secret, and SHALL fail the job when any selected test fails. The existing non-integration gate SHALL remain in place for every matrix job.

#### Scenario: Pull request runs the DB suite

- **WHEN** a pull request is opened or updated
- **THEN** the Linux i386 Debug job builds, runs the non-integration suite and then runs `ctest -L db`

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

### Requirement: Documented DB reproduction

The CI documentation SHALL name the PostgreSQL step, the `db` label and the local command that reproduces it.

#### Scenario: Developer reproduces the DB job

- **WHEN** a developer follows the documented local command
- **THEN** it runs the same `ctest -L db` suite on the current preset with the Compose stack
