# Spec Delta

## ADDED Requirements

### Requirement: TMSrv MAC block list

The settings document SHALL provide an optional `tmsrv.security.mac_block` list. Each entry SHALL contain an `address` with exactly four decimal octets in `0..255`, and at most 200 entries SHALL be accepted. TMSrv SHALL apply the list at boot and SHALL reject a login whose captured MAC matches an entry. TMSrv SHALL NOT read `Mac.txt` at runtime. An invalid entry or an over-limit list SHALL fail startup with a diagnostic naming the key, entry and accepted range.

#### Scenario: Matching MAC is blocked

- **GIVEN** a settings document listing `[1, 2, 3, 4]`
- **WHEN** a client with that MAC completes the account check
- **THEN** TMSrv rejects the login with the MAC-block response

#### Scenario: Non-matching MAC proceeds

- **GIVEN** a settings document listing `[1, 2, 3, 4]`
- **WHEN** a client with a different MAC completes the account check
- **THEN** the login proceeds normally

#### Scenario: Legacy Mac.txt is ignored

- **GIVEN** a settings document with an empty MAC list and a `Mac.txt` containing entries
- **WHEN** TMSrv starts and a login arrives
- **THEN** no entry from `Mac.txt` is used and the file is not read or modified

#### Scenario: Invalid octet

- **GIVEN** a MAC entry containing a value outside `0..255` or fewer or more than four octets
- **WHEN** TMSrv starts
- **THEN** startup fails and the diagnostic names the entry and the accepted four-octet range

#### Scenario: Too many entries

- **GIVEN** more than 200 MAC entries
- **WHEN** TMSrv starts
- **THEN** startup fails and the diagnostic reports the accepted maximum

### Requirement: No TMSrv admin-file flow

TMSrv SHALL NOT provide the `npko` command, SHALL NOT read `Admin.txt`, SHALL NOT maintain an admin-IP list and SHALL NOT write DBSrv's `Admin.txt`. DBSrv SHALL keep its own `Admin.txt` allowlist and its existing re-read behavior for admin connections.

#### Scenario: npko is unavailable

- **GIVEN** a logged-in player sends `npko`
- **WHEN** the command is processed
- **THEN** it is treated as an unknown command and no file is opened or written

#### Scenario: TMSrv does not touch Admin.txt

- **GIVEN** a TMSrv running with a valid settings document
- **WHEN** it starts, serves players and shuts down
- **THEN** it does not read, create, modify or delete `Admin.txt`

#### Scenario: DBSrv admin allowlist still works

- **GIVEN** a DBSrv with an `Admin.txt` entry for an operator address
- **WHEN** that operator connects to the admin port
- **THEN** DBSrv accepts the connection using its own allowlist

### Requirement: Security list reload

TMSrv SHALL provide a `reloadsecurity` command that re-reads and validates `settings.toml` and atomically replaces the active MAC block list. A failed reload SHALL leave the previous list active and SHALL report the validation error. The command SHALL NOT change gameplay settings or write any file.

#### Scenario: Reload applies a new list

- **GIVEN** a running TMSrv with one MAC blocked
- **WHEN** the operator adds another entry and runs `reloadsecurity`
- **THEN** both MACs are blocked without restarting

#### Scenario: Invalid reload keeps the old list

- **GIVEN** a running TMSrv with a valid MAC list
- **WHEN** `settings.toml` is edited to an invalid entry and `reloadsecurity` runs
- **THEN** the command reports the validation error and the previous list remains active

#### Scenario: Reload does not alter gameplay settings

- **GIVEN** a running TMSrv whose gameplay settings are in use
- **WHEN** `reloadsecurity` runs
- **THEN** the game rules and drop rates are unchanged
