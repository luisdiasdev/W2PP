# deploy/linux-service Specification

## Purpose
Defines how an operator installs W2PP on a Linux x86_64 host and keeps both servers running under a service manager, covering the runtime tree, service supervision, secrets, log retention, and upgrade and rollback.

## Requirements

### Requirement: Install layout preserves the runtime tree contract

An installation SHALL place the payload into a persistent runtime root and SHALL
expose the servers at the paths they expect: `<root>/bin/tmsrv`,
`<root>/bin/dbsrv`, the shared content root at `<root>/data` and the log
directory at `<root>/logs`. The runtime root SHALL be discoverable from the
executable's own location, so no path needs to be configured for the installed
layout. Versioned payloads MAY be staged separately for rollback; the runtime
root itself is the installed layout.

#### Scenario: Fresh installation

- **WHEN** an operator unpacks a release and installs it into a new runtime root
- **THEN** the game server, DB server and operator CLIs are present under `<root>/bin`, and a content root placed at `<root>/data` is resolved by both servers without extra configuration

#### Scenario: Log directories exist after installation

- **WHEN** an installation finishes
- **THEN** `<root>/logs` exists and is writable by the service account, and the servers also create it when it is missing rather than discarding log lines

#### Scenario: Unexpected layout

- **WHEN** the servers are started against a runtime root that provides no content root
- **THEN** startup fails with the diagnostics the servers already emit instead of silently running without content

### Requirement: Operator-owned state lives outside the payload

Operator-owned files — `settings.toml`, the per-process runtime overrides files,
the `logs` directory, the PostgreSQL password and the content packs — SHALL live
in the runtime root and outside the versioned payload directory, and SHALL be
exposed at the file names and locations the servers read.

#### Scenario: Upgrading the payload

- **WHEN** a new versioned payload replaces the previous one
- **THEN** `settings.toml`, both runtime overrides files, the database, the content packs and the existing logs are unchanged and are still read by the new binaries

#### Scenario: Missing operator file

- **WHEN** an operator file is absent from the exposed location
- **THEN** the server reports the existing startup diagnostic for that file rather than falling back to a built-in default

#### Scenario: Both servers write only their own state

- **WHEN** a deployment runs both servers from one runtime root
- **THEN** each process writes only its own overrides file and its own log files, and the operator-owned document remains byte-identical

### Requirement: Supervised service units

Each server SHALL run as its own service unit under an unprivileged service
account, with the runtime root as the working directory, so that the content
root, the settings document and `logs/` resolve where the servers expect them.
The units SHALL grant write access only to the log directory and the process's
own runtime overrides file.

#### Scenario: Service start

- **WHEN** the DBSrv unit is started on a booted host with a reachable database
- **THEN** the process runs with the runtime root as its working directory, writes its log under `<root>/logs`, and reports the listening game-server link

#### Scenario: Service shutdown

- **WHEN** the service manager stops a unit
- **THEN** the server follows the same graceful shutdown path as the console quit command and exits successfully

#### Scenario: Interactive console is not required

- **WHEN** a unit runs with no terminal attached
- **THEN** the server starts, serves and shuts down without waiting for console input

#### Scenario: Write access is minimal

- **WHEN** a unit's filesystem permissions are inspected
- **THEN** only the log directory and that process's runtime overrides file are writable under the runtime root, and the content root and settings document are not

### Requirement: Startup ordering and preflight

The service units SHALL start DBSrv before TMSrv and SHALL validate
configuration before a listener is bound.

#### Scenario: Boot order

- **WHEN** the host boots with both units enabled
- **THEN** TMSrv starts only after the DBSrv unit is active, and the DB link connects on the first attempt without the retry ladder exhausting

#### Scenario: Invalid settings document

- **WHEN** `settings.toml` fails validation
- **THEN** the unit fails before the server binds a listener and the failure is visible in the service status and the journal/log with the existing settings diagnostic

#### Scenario: Invalid or missing content

- **WHEN** the content manifest or a required pack is missing or fails validation
- **THEN** the affected unit fails its preflight and does not start a listener

### Requirement: Database password is supplied out of band

The PostgreSQL password SHALL reach DBSrv only through the environment or a
libpq password file that is readable solely by the service account, and SHALL
NOT appear in `settings.toml`, the payload, the unit file or the repository.

#### Scenario: Password supplied by the service environment

- **WHEN** the DBSrv unit starts
- **THEN** the password is read from the service environment or password file and the server connects without any credential in the settings document

#### Scenario: Password file permissions

- **WHEN** the deployment is inspected
- **THEN** the credential file is readable only by the service account and its group, and no copy exists inside the payload directory

### Requirement: Log retention

Log rotation and retention SHALL be performed by the servers themselves: each
server SHALL roll its per-sink log file on a date change and on reaching the
configured size cap, and SHALL delete closed files older than the configured
retention window. The deployment SHALL NOT ship or schedule a separate
log-rotation job for these files.

#### Scenario: Long-running service

- **WHEN** a server has been running long enough to cross a date boundary
- **THEN** it continues in a new dated file for each sink, the previous file is closed and the running process keeps writing without losing lines

#### Scenario: Retention limit reached

- **WHEN** closed log files exceed the configured retention window
- **THEN** the oldest files are removed by the server and no log directory grows without bound

#### Scenario: No external retention job

- **WHEN** an installed deployment is inspected
- **THEN** it contains no log-rotation script, service unit or timer for the server log files, and the retention window is configured through the settings document

### Requirement: Running version is identifiable

Each server and CLI SHALL report the payload version on request without reading
configuration, content or the database, so an operator can identify what a host
is running.

#### Scenario: Version query

- **WHEN** a packaged binary is invoked with the documented version option
- **THEN** it prints the payload version and exits successfully without starting a listener, loading settings or connecting to the database

#### Scenario: Installed versus released version

- **WHEN** an operator compares the reported version with the release they downloaded
- **THEN** the two match, so a partial or failed installation is detectable

### Requirement: Upgrade and rollback by payload swap

Upgrading SHALL replace only the versioned payload and restart the units in
dependency order; rolling back SHALL restore the previous payload.

#### Scenario: Upgrade

- **WHEN** an operator installs a newer payload and restarts DBSrv and then TMSrv
- **THEN** the servers report the new version in their startup log, the database schema contract is verified at DBSrv startup, and operator-owned state is untouched

#### Scenario: Failed upgrade

- **WHEN** the new payload fails its startup preflight
- **THEN** the operator restores the previous payload, restarts the same way, and the servers come back with the previous version and unchanged state

#### Scenario: Schema contract mismatch

- **WHEN** the newer payload requires a schema contract the database does not provide
- **THEN** DBSrv refuses to start with the existing diagnostic and the previous payload remains runnable against the unchanged database

### Requirement: Network exposure is limited to the game port

The deployment SHALL expose only the game listener (`8281`) to
untrusted networks, SHALL keep the DB link (`7514`) reachable only by the local
or explicitly trusted game servers, and SHALL NOT expose the NP admin listener
(`8895`) while that tool is being retired.

#### Scenario: Default firewall posture

- **WHEN** the documented deployment is applied on a public host
- **THEN** only the game port accepts connections from outside the host

#### Scenario: Admin allowlist stays empty

- **WHEN** the settings document is deployed
- **THEN** `admin_ips` is empty, so the admin listener admits no address

### Requirement: Additional game-server instances remain possible

The deployment SHALL provide the single-game-server shape by default while
keeping per-instance state separable, so additional TMSrv instances can be added
without changing the payload: each instance runs against its own runtime root
with its own settings document, runtime overrides file, content root and log
directory, and instance identity (server group, slot and IP) stays in
configuration.

#### Scenario: Adding a second game server

- **WHEN** an operator adds another TMSrv instance using the documented procedure
- **THEN** that instance has its own runtime root, settings document, overrides file and logs, and the shared `[server_list]` admits both addresses

#### Scenario: Duplicate instance identity

- **WHEN** two instances resolve to the same server group slot
- **THEN** the deployment documentation's verification step identifies the conflict instead of one instance silently taking over the other's slot

#### Scenario: One instance cannot see another's state

- **GIVEN** two TMSrv instances running against different runtime roots
- **WHEN** either instance persists a runtime value or writes a log entry
- **THEN** the files land in that instance's root and the other instance's files are untouched
