# config/server-settings Specification

## Purpose

Gives both servers one validated settings document for deployment and gameplay configuration, with a predictable precedence order, strict validation, a migration path from the legacy files and a separate store for values the servers change at runtime.

## Requirements

### Requirement: Single settings document

Both servers SHALL read deployment and gameplay settings from one TOML document in the runtime tree. A missing or unreadable settings document SHALL be a startup failure with a diagnostic that names the path. Neither server SHALL read `Config.txt`, `gameconfig.txt`, `localip.txt`, `serverlist.txt`, `biserver.txt` or `redirect.txt` for settings.

#### Scenario: Settings document is the only source

- **GIVEN** a runtime tree containing a valid settings document and legacy settings files with conflicting values
- **WHEN** either server starts
- **THEN** it uses the values from the settings document and ignores the legacy files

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

Values the servers change while running SHALL be persisted to a server-owned runtime overrides file, written atomically so a crash cannot leave a partial file. The settings document SHALL NOT be modified by either server. On boot, runtime overrides SHALL be applied over the settings values.

#### Scenario: Admin change survives restart

- **GIVEN** a running TMSrv whose admin changed a tunable gameplay value
- **WHEN** the server is restarted with the same settings document
- **THEN** the changed value is restored from the runtime overrides file

#### Scenario: Settings file is untouched

- **GIVEN** a running server that changes a runtime value
- **WHEN** the file is inspected after the change
- **THEN** the settings document is byte-identical to its state before the change

#### Scenario: Interrupted write

- **WHEN** the process dies while persisting runtime overrides
- **THEN** the previous complete overrides file remains readable and startup succeeds with it

### Requirement: Settings migration from legacy files

A migration operation SHALL convert a legacy runtime tree into the settings document and the runtime overrides file. It SHALL report every key it mapped, defaulted or rejected, SHALL fail when a legacy value cannot be represented, and SHALL produce settings that load with the same effective values as the legacy files.

#### Scenario: Legacy tree converts

- **GIVEN** a legacy runtime tree with all supported settings files
- **WHEN** the migration runs
- **THEN** it writes a settings document and runtime overrides file that load successfully and reproduce the legacy effective values

#### Scenario: Unsupported legacy value

- **GIVEN** a legacy file containing an out-of-range value
- **WHEN** the migration runs
- **THEN** it reports the file, key and rejected value, exits non-zero and does not claim success

#### Scenario: Re-running the migration

- **GIVEN** a tree already migrated
- **WHEN** the migration runs again
- **THEN** it reports the existing files rather than silently overwriting operator edits

### Requirement: Validation without side effects

Both servers SHALL support a check mode that loads and validates the settings document and exits without binding a listener, connecting to the database or writing any file.

#### Scenario: Valid document

- **WHEN** the check mode runs against a valid settings document
- **THEN** it exits successfully and writes no file

#### Scenario: Invalid document

- **WHEN** the check mode runs against an invalid settings document
- **THEN** it exits non-zero with the same diagnostic a normal startup would produce

### Requirement: Secret non-disclosure

Settings diagnostics and logs SHALL NOT contain the PostgreSQL password, the redirect client password or any other secret value. A failed connection or parse SHALL identify the key and the endpoint without echoing the secret.

#### Scenario: Failed connection does not leak the password

- **WHEN** DBSrv fails to connect using an invalid password
- **THEN** the diagnostic names the host, port, database and user but not the password

### Requirement: Content pack location

The settings document SHALL provide the content root, the manifest path relative to that root and whether pack integrity hashes are verified. Paths SHALL resolve relative to the executable directory. A missing manifest, an unreadable path or a missing `[content]` section for a process that requires content SHALL be a startup failure with a diagnostic.

#### Scenario: Default content location

- **GIVEN** a settings document with no `[content]` overrides
- **WHEN** a server that requires content starts
- **THEN** it loads the manifest from the documented default root and path

#### Scenario: Operator override

- **GIVEN** a settings document naming a different content root and manifest
- **WHEN** a server starts
- **THEN** it loads the manifest from that location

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
