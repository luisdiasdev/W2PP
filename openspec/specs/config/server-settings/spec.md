# config/server-settings Specification

## Purpose

Gives both servers one validated settings document for deployment and gameplay configuration, with a predictable precedence order, strict validation, a migration path from the legacy files and a separate store for values the servers change at runtime.

## Requirements

### Requirement: Single settings document

Both servers SHALL read deployment and gameplay settings from one TOML document
at `<root>/settings.toml` in the runtime tree, so one document configures both
processes of a deployment. A missing or unreadable settings document SHALL be a
startup failure with a diagnostic that names the resolved path. Neither server
SHALL read `Config.txt`, `gameconfig.txt`, `localip.txt`, `serverlist.txt`,
`biserver.txt` or `redirect.txt` for settings.

#### Scenario: Settings document is the only source

- **GIVEN** a runtime tree containing a valid settings document and legacy settings files with conflicting values
- **WHEN** either server starts
- **THEN** it uses the values from the settings document and ignores the legacy files

#### Scenario: One document configures both servers

- **GIVEN** one runtime root holding a settings document with both server sections
- **WHEN** DBSrv and TMSrv start from that root
- **THEN** each process validates and applies its own sections of the same document at the same path

#### Scenario: Missing settings document

- **WHEN** DBSrv or TMSrv starts without a settings document
- **THEN** startup fails with a non-zero exit code and a diagnostic naming the expected path

#### Scenario: Legacy files are not created

- **GIVEN** a server started with a valid settings document
- **WHEN** it runs, changes a runtime value and shuts down cleanly
- **THEN** no legacy settings file is created or rewritten

### Requirement: Strict validation with actionable diagnostics

The settings loader SHALL validate every value against the range or enumeration the legacy reader enforced, SHALL reject unknown keys and missing required sections, and SHALL report the file, key and accepted range for the first error. A rejected document SHALL prevent startup.

#### Scenario: Out-of-range value

- **GIVEN** a settings document whose game party bonus is outside 50–200
- **WHEN** TMSrv starts
- **THEN** startup fails and the diagnostic names the key and the accepted 50–200 range

#### Scenario: Unknown key

- **GIVEN** a settings document containing a misspelled key
- **WHEN** either server starts
- **THEN** startup fails and the diagnostic names the unknown key

#### Scenario: Unsupported document version

- **GIVEN** a settings document whose declared version is newer than the binary supports
- **WHEN** either server starts
- **THEN** startup fails and instructs the operator to upgrade the binary

### Requirement: Defined precedence

Settings SHALL resolve in the order built-in defaults, settings document, then environment variable. Environment variables SHALL override the corresponding file value for every key that has a documented override, and credentials SHALL be readable from the environment without appearing in the settings document.

#### Scenario: Environment overrides the file

- **GIVEN** a settings document naming one PostgreSQL host
- **WHEN** the corresponding environment variable names a different reachable host
- **THEN** DBSrv connects to the environment-specified host

#### Scenario: Default applies when omitted

- **GIVEN** an optional key omitted from the settings document and its environment override unset
- **WHEN** the server starts
- **THEN** the documented built-in default is used

### Requirement: Server list and group selection

The settings document SHALL describe the server groups, each with its own address and its game-server addresses, and SHALL preserve the legacy lookup: a server selects the group whose own address matches one of the machine's local addresses, and a loopback address is always considered local. Entries beyond the supported maximum SHALL be rejected rather than truncated.

#### Scenario: Group selected from local address

- **GIVEN** a server-list section whose group 0 own address matches a local IPv4 address
- **WHEN** TMSrv starts
- **THEN** it selects group 0, derives its server index from the matching game-server entry and connects to that group's database address

#### Scenario: No matching group

- **GIVEN** a server-list section with no address matching the machine
- **WHEN** either server starts
- **THEN** startup fails with a diagnostic naming the local address and the configured groups

#### Scenario: Too many groups or peers

- **GIVEN** a server-list section exceeding the supported group or peer count
- **WHEN** either server starts
- **THEN** startup fails instead of silently truncating the list

### Requirement: DBSrv connection, security and redirect settings

The settings document SHALL provide the PostgreSQL connection values, the credential-hashing policy, the failed-verification policy and the optional redirect target. DBSrv SHALL refuse to start when a required value is absent or invalid, and the password SHALL NOT be accepted from the settings document.

#### Scenario: Database refused at startup

- **GIVEN** a settings document naming an unreachable database
- **WHEN** DBSrv starts
- **THEN** startup fails with a non-zero exit code and a message naming the host, port and database

#### Scenario: Redirect credentials

- **GIVEN** a redirect section with a host, port and client identity but no password in the document
- **WHEN** the redirect password is supplied through its environment variable
- **THEN** DBSrv connects with that credential and the value does not appear in logs or diagnostics

#### Scenario: Redirect disabled

- **GIVEN** a settings document with the redirect target disabled or absent
- **WHEN** DBSrv starts
- **THEN** it listens normally and does not attempt a redirect connection

### Requirement: TMSrv address, billing and game settings

The settings document SHALL provide TMSrv's local address, optional billing target and every gameplay rule currently read from `gameconfig.txt`, including event, drop-bonus, treasure, billing and miscellaneous sections. Defaults SHALL match the values the legacy server generated when its file was absent.

#### Scenario: Billing omitted

- **GIVEN** a settings document with no billing target
- **WHEN** TMSrv starts
- **THEN** it starts without a billing link and no billing connection is attempted

#### Scenario: Game settings take effect

- **GIVEN** a settings document with a non-default party bonus and potion delay
- **WHEN** TMSrv starts and reports status
- **THEN** the reported and applied values match the document

#### Scenario: Invalid treasure entry

- **GIVEN** a treasure entry with fewer or more than the required item and rate fields
- **WHEN** TMSrv starts
- **THEN** startup fails and the diagnostic names the entry and the expected field count

### Requirement: Runtime overrides are separate from settings

Values the servers change while running SHALL be persisted to a process-owned
runtime overrides file in the runtime root — `dbsrv.runtime.toml` for DBSrv and
`tmsrv.runtime.toml` for TMSrv — written atomically so a crash cannot leave a
partial file. Each process SHALL read and write only its own overrides file, and
neither server SHALL modify the settings document or the other process's
overrides file. On boot, runtime overrides SHALL be applied over the settings
values.

#### Scenario: Admin change survives restart

- **GIVEN** a running TMSrv whose admin changed a tunable gameplay value
- **WHEN** the server is restarted with the same settings document
- **THEN** the changed value is restored from the runtime overrides file

#### Scenario: Settings file is untouched

- **GIVEN** a running server that changes a runtime value
- **WHEN** the file is inspected after the change
- **THEN** the settings document is byte-identical to its state before the change

#### Scenario: Both servers share one runtime root

- **GIVEN** DBSrv and TMSrv running from the same runtime root
- **WHEN** each persists a runtime value it owns
- **THEN** both overrides files exist side by side and neither process's values are lost or overwritten by the other

#### Scenario: Interrupted write

- **WHEN** the process dies while persisting runtime overrides
- **THEN** the previous complete overrides file remains readable and startup succeeds with it

### Requirement: Settings migration from legacy files

A migration operation SHALL convert a legacy runtime tree into the settings
document plus one runtime overrides file per process in the target runtime root.
It SHALL report every key it mapped, defaulted or rejected, SHALL fail when a
legacy value cannot be represented, and SHALL produce settings that load with the
same effective values as the legacy files.

#### Scenario: Legacy tree converts

- **GIVEN** a legacy runtime tree with all supported settings files
- **WHEN** the migration runs against an output root
- **THEN** it writes `<root>/settings.toml`, `<root>/dbsrv.runtime.toml` and `<root>/tmsrv.runtime.toml`, and all three load successfully with the legacy effective values

#### Scenario: Unsupported legacy value

- **GIVEN** a legacy file containing an out-of-range value
- **WHEN** the migration runs
- **THEN** it reports the file, key and rejected value, exits non-zero and does not claim success

#### Scenario: Re-running the migration

- **GIVEN** a tree already migrated
- **WHEN** the migration runs again
- **THEN** it reports the existing files rather than silently overwriting operator edits

### Requirement: Validation without side effects

Both servers SHALL support a check mode that resolves the runtime root exactly as
a normal start does, loads and validates the settings document from that root and
exits without binding a listener, connecting to the database or writing any file.
Root selection SHALL be accepted in check mode so a validated document and a
running document cannot diverge.

#### Scenario: Valid document

- **WHEN** the check mode runs against a valid settings document
- **THEN** it exits successfully and writes no file

#### Scenario: Invalid document

- **WHEN** the check mode runs against an invalid settings document
- **THEN** it exits non-zero with the same diagnostic a normal startup would produce

#### Scenario: Check mode honors root selection

- **GIVEN** two runtime roots, one with a valid document and one with an invalid one
- **WHEN** the check mode runs against the root holding the valid document
- **THEN** it validates that document and reports the path it read

### Requirement: Secret non-disclosure

Settings diagnostics and logs SHALL NOT contain the PostgreSQL password, the redirect client password or any other secret value. A failed connection or parse SHALL identify the key and the endpoint without echoing the secret.

#### Scenario: Failed connection does not leak the password

- **WHEN** DBSrv fails to connect using an invalid password
- **THEN** the diagnostic names the host, port, database and user but not the password

### Requirement: Content pack location

The settings document SHALL provide the content root, the manifest path relative
to that root and whether pack integrity hashes are verified. Paths SHALL resolve
relative to the runtime root, the content root SHALL default to `data` and the
manifest SHALL default to `manifest.toml` directly below it. A missing manifest,
an unreadable path or a missing `[content]` section for a process that requires
content SHALL be a startup failure with a diagnostic.

#### Scenario: Default content location

- **GIVEN** a settings document with no `[content]` overrides
- **WHEN** a server that requires content starts
- **THEN** it loads `<root>/data/manifest.toml` and the packs named by that manifest

#### Scenario: Operator override

- **GIVEN** a settings document naming a different content root and manifest
- **WHEN** a server starts
- **THEN** it loads the manifest from that location, resolved against the runtime root

#### Scenario: Missing manifest

- **GIVEN** a settings document whose content root contains no manifest
- **WHEN** either server starts
- **THEN** startup fails with a diagnostic naming the resolved manifest path

#### Scenario: Hash verification enabled

- **GIVEN** a settings document with hash verification enabled
- **WHEN** a pack file does not match its manifest hash
- **THEN** startup fails and names the pack and the mismatch

#### Scenario: Importer ignores content

- **GIVEN** the importer loading the same settings document
- **WHEN** the content section is absent or points at no pack
- **THEN** the importer still starts, because it does not consume content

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

### Requirement: Log policy settings

The settings document SHALL provide a `[logs]` section with `keep_days` and
`max_file_mb`. `keep_days` SHALL bound how long a closed log file is retained and
`max_file_mb` SHALL bound the size of one log file, both validated against the
documented range. A value outside the range or an unknown key in the section
SHALL fail startup with a diagnostic naming the key and the accepted range.

#### Scenario: Defaults apply when the section is omitted

- **GIVEN** a settings document with no `[logs]` section
- **WHEN** either server starts
- **THEN** it applies the documented defaults for retention and file size

#### Scenario: Out-of-range policy

- **GIVEN** a settings document with a non-positive `keep_days` or `max_file_mb`
- **WHEN** either server starts
- **THEN** startup fails with a diagnostic naming the key and its accepted range

#### Scenario: Unknown log key

- **GIVEN** a settings document with an unrecognized key in `[logs]`
- **WHEN** either server starts
- **THEN** startup fails with the strict-validation diagnostic for that key
