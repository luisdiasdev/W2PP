# Spec Delta

## MODIFIED Requirements

### Requirement: Database configuration and startup validation

DBSrv SHALL read connection settings from the shared settings document and SHALL allow environment variables to override every setting. DBSrv SHALL refuse to start when the database is unreachable, the credentials are rejected or the schema version is newer than the binary supports, and SHALL NOT fall back to legacy files.

#### Scenario: Database unreachable

- **WHEN** DBSrv starts and cannot connect within the configured timeout
- **THEN** startup fails with a non-zero exit code and a message naming the host, port and database

#### Scenario: Environment override

- **GIVEN** the settings document names one database host
- **WHEN** the corresponding environment variable names another reachable host
- **THEN** DBSrv connects to the environment-specified host

#### Scenario: Newer schema

- **WHEN** the schema version in the database is newer than the version supported by the binary
- **THEN** DBSrv refuses to start and instructs the operator to upgrade the binary
