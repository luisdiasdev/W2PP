# Spec Delta

## MODIFIED Requirements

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

## ADDED Requirements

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
