# Spec Delta

## MODIFIED Requirements

### Requirement: Runtime status and diagnostics sinks

The runtime SHALL provide a status snapshot equivalent to the former painted
window — server group/index, connection counts, uptime, billing and event state —
available on demand and periodically in the log. Log, day-log, chat-log and
item-log entries SHALL be written under `<root>/logs` as
`<instance>-<sink>-YYYYMMDD.log`, where the instance token identifies the
process, the sink token names the stream and the date is the day the entry
belongs to. Writing SHALL append within a day and roll over on the date change or
when the file reaches the configured size cap. Rotation and retention SHALL be
performed in-process; no external log-rotation job SHALL be required.

#### Scenario: Status on demand

- **WHEN** the operator requests status
- **THEN** the current server identity, uptime, connected-user count and link states are printed without disturbing gameplay

#### Scenario: Log content remains usable

- **WHEN** the server writes a log entry
- **THEN** the entry still contains the message plus account/IP context and is appended to the day's file for its sink under `<root>/logs`

#### Scenario: Restart appends to the day's file

- **GIVEN** a server that already wrote entries for the current day
- **WHEN** it is restarted on the same day
- **THEN** the new entries are appended to the same per-sink file instead of creating a second file for the same day

#### Scenario: Rollover on date change

- **WHEN** the date changes while a server is running
- **THEN** the next entry for each sink opens a new dated file and the previous file is closed with no lines lost

#### Scenario: Rollover at the size cap

- **WHEN** a sink file reaches the configured size cap before the date changes
- **THEN** the server continues in a continuation file for that sink and day, and no entry is dropped

#### Scenario: Retention removes aged files

- **WHEN** a closed log file is older than the configured retention window
- **THEN** it is deleted, the active file is never deleted, and nothing outside the log directory is touched

#### Scenario: Log directory is missing

- **GIVEN** a runtime root without a `logs` directory
- **WHEN** a server starts
- **THEN** it creates the directory, and a directory it cannot create is reported instead of silently discarding lines

## ADDED Requirements

### Requirement: Runtime root resolution

Each server SHALL resolve one runtime root and change its working directory to
it. The root SHALL come from the `--root` option when given, otherwise from the
`W2PP_ROOT` environment variable, otherwise from the parent directory of the
executable's directory. An unresolvable or unusable root SHALL be a startup
failure with a diagnostic naming the attempted root. Server executables SHALL NOT
accept a settings-document override, so a validation pass and a boot always read
the same document.

#### Scenario: Derived root from the installed layout

- **GIVEN** a runtime tree with the servers in `<root>/bin`
- **WHEN** a server starts without any root option
- **THEN** it resolves `<root>`, changes its working directory there and reads `<root>/settings.toml`

#### Scenario: Explicit root option

- **WHEN** a server is started with `--root <dir>`
- **THEN** it uses that directory as the runtime root regardless of the executable's location or the environment

#### Scenario: Environment root

- **GIVEN** a process environment that sets the root variable
- **WHEN** a server starts without a root option
- **THEN** it uses the environment directory as the runtime root

#### Scenario: Option beats environment

- **GIVEN** both a root option and a different root environment value
- **WHEN** a server starts
- **THEN** the option's directory is used

#### Scenario: Unusable root

- **WHEN** the resolved directory does not exist or cannot be entered
- **THEN** startup fails with a non-zero exit code and a diagnostic naming the attempted root

#### Scenario: Two roots on one host

- **GIVEN** two prepared runtime roots on one host
- **WHEN** one server is started against each root
- **THEN** each process reads its own settings document, overrides file, content root and log directory, and neither observes the other's files
