# Spec Delta

## ADDED Requirements

### Requirement: Install rules for the runtime payload

The project SHALL provide install rules that place every executable, the sample
settings document and the service definitions into a prefix with the on-disk
layout the servers expect, so a single install command produces a runnable
payload without the build tree.

#### Scenario: Installing a Release build

- **WHEN** a Linux x86_64 Release build is installed to a prefix
- **THEN** `tmsrv` and `dbsrv` are installed under `<prefix>/TMSRV/run` and `<prefix>/DBSRV/run`, the operator CLIs are installed into a directory on the payload, and the sample settings document and service definitions are included

#### Scenario: Install from the build tree

- **WHEN** the installed payload is inspected
- **THEN** it contains no object files, test executables, build metadata or absolute build-directory paths, and no file references the directory the build ran in

#### Scenario: Windows build unchanged

- **WHEN** a Windows x64 preset is configured and built
- **THEN** the existing opt-in `W2PP_RELEASE_ROOT` copy behavior is unchanged and no Linux-only packaging step runs

### Requirement: Versioned Linux release archive

The project SHALL produce one versioned Linux x86_64 release archive from the
existing Release preset, containing the servers, the operator CLIs, the sample
settings document and the service definitions, and SHALL record the same version
the servers report at startup.

#### Scenario: Archive name and version

- **WHEN** the package target is built for the Linux x86_64 Release configuration
- **THEN** the archive name contains the project version and the target, and unpacking it yields the documented directory layout

#### Scenario: Version consistency

- **WHEN** a packaged server is asked for its version
- **THEN** it reports the same version as the archive name and the packaged version metadata, and the version comes from one source in the build

#### Scenario: Reproducible contents

- **WHEN** two package builds run from the same commit and configuration
- **THEN** each archive contains the same set of files with the same layout, and only timestamps or build identifiers may differ

#### Scenario: No operator data or secrets

- **WHEN** the archive contents are inspected
- **THEN** they contain no `settings.toml`, `runtime.toml`, database password, database dump, content pack, log file or credential of any kind

#### Scenario: Runtime dependency closure

- **WHEN** the packaged servers are inspected for their required shared libraries
- **THEN** every non-system library either ships inside the archive or is named as an install prerequisite in the deployment documentation, and the packaging step reports a missing library instead of shipping an archive that cannot start

### Requirement: Packaging does not replace the development build

The package and install rules SHALL be additive: configuring, building and
testing any preset SHALL behave as before when the packaging step is not
requested.

#### Scenario: Default build

- **WHEN** a developer configures and builds a preset without requesting a package
- **THEN** no archive is produced, nothing is written outside the build tree, and the existing test presets still run

#### Scenario: Packaging step in CI

- **WHEN** CI packages a Release build
- **THEN** it runs the same configure and build commands as the validation jobs and only adds the package step
