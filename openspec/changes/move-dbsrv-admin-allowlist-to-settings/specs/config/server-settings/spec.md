# Spec Delta

## ADDED Requirements

### Requirement: DBSrv admin allowlist

The settings document SHALL provide an optional `dbsrv.admin_ips` list of IPv4 addresses, at most `MAX_ADMIN` entries. Each entry SHALL be a valid dotted-quad address, duplicates SHALL be rejected, and an invalid entry SHALL fail startup with the key, entry and accepted format. DBSrv SHALL apply the list into its admin-IP table at boot and SHALL NOT read `Admin.txt` at runtime.

#### Scenario: Listed address is accepted

- **GIVEN** a settings document whose `dbsrv.admin_ips` contains `127.0.0.1`
- **WHEN** the operator connects to the admin port from that address
- **THEN** DBSrv proceeds with the existing admin ID/password challenge

#### Scenario: Unlisted address is rejected

- **GIVEN** a settings document whose list does not contain the caller address
- **WHEN** the caller connects to the admin port
- **THEN** DBSrv logs the rejected address and closes the connection without a challenge

#### Scenario: Empty list disables admin access

- **GIVEN** a settings document with no `dbsrv.admin_ips`
- **WHEN** an admin connects
- **THEN** no address is accepted, matching the old missing `Admin.txt` behavior

#### Scenario: Legacy Admin.txt is ignored

- **GIVEN** a settings document with one address and an `Admin.txt` with different addresses
- **WHEN** DBSrv starts and an admin connects
- **THEN** the settings address is used and `Admin.txt` is not read or modified

#### Scenario: Invalid entry

- **GIVEN** an entry that is not a dotted-quad IPv4 address or is out of range
- **WHEN** DBSrv starts
- **THEN** startup fails and the diagnostic names the list index and the accepted format

#### Scenario: Too many entries or duplicate

- **GIVEN** more than `MAX_ADMIN` entries or the same address twice
- **WHEN** DBSrv starts
- **THEN** startup fails and reports the limit or the duplicated index

### Requirement: DBSrv security reload

DBSrv SHALL provide a `reloadsecurity` command that re-reads and validates `settings.toml` and atomically replaces the admin allowlist. A failed reload SHALL leave the previous list active and SHALL report the validation error. The command SHALL NOT change the PostgreSQL connection, gameplay or content settings.

#### Scenario: Reload adds an address

- **GIVEN** a running DBSrv with one allowed address
- **WHEN** the operator adds another address and runs `reloadsecurity`
- **THEN** the new address is accepted without restarting DBSrv

#### Scenario: Invalid reload keeps the old list

- **GIVEN** a running DBSrv with a valid allowlist
- **WHEN** `settings.toml` is edited to an invalid address and `reloadsecurity` runs
- **THEN** the command reports the diagnostic and the previous allowlist remains active
