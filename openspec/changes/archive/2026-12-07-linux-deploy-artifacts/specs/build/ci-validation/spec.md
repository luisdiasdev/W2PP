# Spec Delta

## REMOVED Requirements

### Requirement: No deployment or publishing

**Reason**: The project now ships a versioned Linux release archive, and the
only repeatable way to produce it is CI. The previous requirement forbade all
publishing, which would force operators to build on the target host.

**Migration**: Validation runs (pull requests, branch pushes, manual dispatch)
keep the previous guarantees — read-only permissions, no secrets, no published
artifacts, no deployment. Publishing is confined to version-tag runs and is
described by the new requirements below.

## ADDED Requirements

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
