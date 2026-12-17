# host/headless-runtime Specification

## Purpose

Defines how both servers start, run their periodic work and shut down as headless processes, replacing the Win32 window procedure and menu with an event loop, console controls and signals.

## Requirements

### Requirement: Headless process lifecycle

Both servers SHALL start from a console entry point with no window, message pump, GDI surface or desktop dependency. A normal start SHALL return only when the server has shut down; startup failures SHALL produce a diagnostic and a non-zero exit code.

#### Scenario: Start on a host with no interactive desktop

- **WHEN** the game server or DB server is launched in a non-interactive session
- **THEN** it starts, initializes configuration and begins listening without requiring or creating a window

#### Scenario: Boot configuration is missing

- **WHEN** a required startup file or listener cannot be initialized
- **THEN** the failure is written to the log and standard error, resources acquired so far are released, and the process exits non-zero

#### Scenario: Normal shutdown exit code

- **WHEN** the server completes a requested graceful shutdown
- **THEN** it flushes the shutdown work and exits with success

### Requirement: Periodic tick scheduling

The runtime SHALL invoke each server's existing periodic handlers at its legacy cadence: TMSrv's second-tick every 500 ms and minute-tick every 12,000 ms, and DBSrv's second-tick every 1,000 ms. Ticks SHALL be scheduled from a monotonic clock and SHALL NOT overlap: a new tick is scheduled only after the previous one returns.

#### Scenario: Tick cadence

- **WHEN** the server has been running for ten seconds
- **THEN** the second-tick handler has been invoked about twenty times and the minute-tick handler about once

#### Scenario: Handler exceeds its interval

- **WHEN** a tick handler takes longer than its interval
- **THEN** the next tick is scheduled after it completes and no concurrent invocation occurs

#### Scenario: Existing timing semantics are preserved

- **WHEN** gameplay logic compares counters or calendar fields
- **THEN** it observes the same 500 ms/12 s tick behavior as the previous host, including the existing unit conventions

### Requirement: Graceful shutdown

A shutdown request — console quit, interrupt signal or termination signal — SHALL stop accepting new connections, close client/DB/admin/billing links, persist the state the legacy shutdown path persisted (including guild data and logs), flush diagnostics and exit cleanly.

#### Scenario: Operator requests quit

- **WHEN** the operator issues the quit command or sends an interrupt
- **THEN** the server stops accepting, performs the legacy shutdown writes, closes links and exits without losing buffered log lines

#### Scenario: Shutdown during active traffic

- **WHEN** shutdown is requested while clients are connected
- **THEN** no new sessions are admitted, existing work is allowed to finish its current callback, and the process terminates without deadlock

### Requirement: Operator console replaces the window menu

The runtime SHALL expose the former menu actions as console commands: reload mobs, reboot, save all, read guild, read guild names, read game configuration and exit. Commands SHALL be applied on the event-loop thread in submission order.

#### Scenario: Save-all command

- **WHEN** the operator enters the save-all command
- **THEN** the server performs the same save-all operation previously triggered by the menu and reports completion

#### Scenario: Command ordering

- **WHEN** the operator submits several commands in quick succession
- **THEN** they are applied in the order submitted and cannot interleave with a partially executing command

### Requirement: Single-threaded world mutation

Gameplay state, timers and session state SHALL be mutated only on the event-loop thread. Any input acquisition that needs another thread SHALL hand work to the event loop as queued tasks rather than touching world state directly.

#### Scenario: Console input arrives during a tick

- **WHEN** a console command is read while a tick handler is running
- **THEN** the command waits and executes only after the current handler returns

#### Scenario: No unsynchronized shared state

- **WHEN** the process runs under normal traffic and console use
- **THEN** no world-state field is read or written concurrently from two threads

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

### Requirement: POSIX terminal and signal integration

On Linux x86_64 the runtime SHALL detect whether stdin is a terminal, start the
console reader only for a TTY or when the force-console option is set, and route
SIGINT and SIGTERM through the same graceful shutdown path as the console quit
command. It SHALL not require a Windows console or desktop session.

#### Scenario: Interactive console on Linux

- **WHEN** the Linux server starts with stdin attached to a terminal
- **THEN** it reads console commands and executes them on the event-loop thread in submission order

#### Scenario: Piped console commands

- **WHEN** stdin is a pipe and the force-console option is set
- **THEN** the server reads and executes commands from the pipe

#### Scenario: Interrupt from the terminal

- **WHEN** a Linux server receives SIGINT
- **THEN** it stops accepting, performs the graceful shutdown writes and exits successfully

#### Scenario: Termination from a service manager

- **WHEN** a Linux server receives SIGTERM
- **THEN** it follows the same graceful shutdown path as SIGINT and the quit command

#### Scenario: No interactive input

- **WHEN** stdin is not a terminal and the force-console option is unset
- **THEN** the console reader is not started and the server continues serving network traffic

#### Scenario: Windows console unchanged

- **WHEN** a Windows x64 server runs with an interactive console
- **THEN** it uses the existing console and signal behavior without requiring the POSIX detection path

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
