# deploy/linux-service Specification

## Purpose
Defines how an operator installs W2PP on a Linux x86_64 host and keeps both servers running under a service manager, covering the runtime tree, service supervision, secrets, log retention, and upgrade and rollback.

## Requirements

### Requirement: Install layout preserves the runtime tree contract

An installation SHALL place the payload into a persistent runtime root and SHALL
expose the servers at the paths they expect: `<root>/TMSRV/run/tmsrv`,
`<root>/DBSRV/run/dbsrv` and the shared content root at `<root>/Common`, so the
executable-relative `../../Common` lookup resolves without extra
configuration. Versioned payloads MAY be staged separately for rollback; the
runtime root itself is the installed layout.

#### Scenario: Fresh installation

- **WHEN** an operator unpacks a release into a new directory
- **THEN** the game server, DB server and operator CLIs are present at the documented paths, and a content root placed at `<root>/Common` is resolved by both servers

#### Scenario: Log directories exist after installation

- **WHEN** an installation finishes and the servers start
- **THEN** each server's run directory already contains `Log/`, `DayLog/`, `chat_log/` and `item_log/`, because the servers open their dated files without creating the directories and a missing one discards every line for that sink

#### Scenario: Unexpected layout

- **WHEN** the servers are started from a directory that does not provide the shared content root at the relative location
- **THEN** startup fails with the diagnostics the servers already emit instead of silently running without content

### Requirement: Operator-owned state lives outside the payload

Operator-owned files — `settings.toml`, `runtime.toml`, the log directories, the
PostgreSQL password and the content packs — SHALL live outside the versioned
payload directory, and the run directory SHALL expose them at the file names the
servers read.

#### Scenario: Upgrading the payload

- **WHEN** a new versioned payload replaces the previous one
- **THEN** `settings.toml`, `runtime.toml`, the database, the content packs and the existing logs are unchanged and are still read by the new binaries

#### Scenario: Missing operator file

- **WHEN** an operator file is absent from the exposed location
- **THEN** the server reports the existing startup diagnostic for that file rather than falling back to a built-in default

### Requirement: Supervised service units

Each server SHALL run as its own service unit under an unprivileged service
account, with the executable directory as the working directory, so that the
runtime tree, `Log/` and `DayLog/` are created where the servers expect them.

#### Scenario: Service start

- **WHEN** the DBSrv unit is started on a booted host with a reachable database
- **THEN** the process runs with the run directory as its working directory, writes its log under that directory, and reports the listening game-server link

#### Scenario: Service shutdown

- **WHEN** the service manager stops a unit
- **THEN** the server takes its existing graceful `SIGTERM` path, flushes logs and exits with status 0 within the unit's stop timeout

#### Scenario: Interactive console is not required

- **WHEN** a unit runs with standard input detached from a terminal
- **THEN** the server starts and serves traffic without waiting for console input, and no unit depends on a TTY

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

The deployment SHALL rotate the in-tree `Log/`, `DayLog/`, `chat_log/` and
`item_log/` files under a bounded retention policy, because the servers append
to them for the lifetime of the process.

#### Scenario: Long-running service

- **WHEN** a server has been running long enough to exceed the configured rotation period
- **THEN** the active log file is rotated, earlier files are retained up to the configured count and compressed, and the running process keeps writing without losing lines

#### Scenario: Retention limit reached

- **WHEN** rotated files exceed the retention count
- **THEN** the oldest files are removed and no log directory grows without bound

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
keeping instance identity (server group, slot and IP) in configuration, so
additional TMSrv instances can be added without changing the payload.

#### Scenario: Adding a second game server

- **WHEN** an operator adds another TMSrv instance to the same group using the documented procedure
- **THEN** each instance has its own run directory, settings file and logs, and the shared `[server_list]` admits both addresses

#### Scenario: Duplicate instance identity

- **WHEN** two instances resolve to the same server group slot
- **THEN** the deployment documentation's verification step identifies the conflict instead of one instance silently taking over the other's slot
