# storage/guild-state Specification

## Purpose
TBD - created by archiving change move-guild-state-to-db. Update Purpose after archive.

## Requirements

### Requirement: Authoritative guild persistence

DBSrv SHALL treat PostgreSQL as the only writable store for guild world state. Guild state SHALL include the guild counter, the five guild zones, challenge bids, guild info, war and ally relations, guild-name overrides and the guild item-transfer map. DBSrv and TMSrv SHALL NOT read or automatically write `Common/GuildInfo`, `Common/Guild_<group>_<server>.txt`, `Common/Chall_<group>_<server>.txt` or `Trans.txt` at runtime.

#### Scenario: State survives a restart

- **GIVEN** a guild counter, castle ownership, city tax and challenge bids in the database
- **WHEN** DBSrv and TMSrv restart
- **THEN** TMSrv receives the same counter, ownership, tax and bids, and guild creation continues from the stored counter

#### Scenario: Legacy files are ignored

- **GIVEN** a database with guild state and a legacy tree containing conflicting guild files
- **WHEN** either server starts
- **THEN** the database values are used and no legacy guild file is read or rewritten

#### Scenario: No runtime guild files

- **GIVEN** servers running against a valid database
- **WHEN** a guild is created, challenged, taxed or reset
- **THEN** no `Guild_*.txt`, `Chall_*.txt`, `GuildInfo` or `Trans.txt` file is created, modified or deleted

### Requirement: Group and server scoping

Every guild-state row SHALL be scoped to the server group and, where the legacy state was per game server, to the game-server index. Guild counters, zones and challenge bids SHALL be independent per `(group, server)`; guild info and war/ally SHALL be scoped to the group and the guild identifier, which already embeds the game-server index; the transfer map SHALL be scoped to the group and its sequence. Guild-name overrides SHALL be scoped to `(group, server, guild)`.

#### Scenario: Servers in one group stay independent

- **GIVEN** two game servers in the same group with different counters and zone owners
- **WHEN** either server reconnects or restarts
- **THEN** it receives only its own counter, zones and challenge bids

#### Scenario: Groups stay independent

- **GIVEN** two server groups using the same database
- **WHEN** both run guild battles
- **THEN** each group's guild info, relations and zone state remain separate

#### Scenario: Guild identifier keeps its server

- **GIVEN** a guild created on game server 3
- **WHEN** its info and relations are stored and read back
- **THEN** the guild identifier and its embedded server index are unchanged

### Requirement: Startup synchronization and readiness

When a game server connects, DBSrv SHALL send the current snapshot for that `(group, server)` after the existing index handshake. The snapshot SHALL include the guild counter, zones, challenge bids, guild info, war/ally relations and guild-name overrides. TMSrv SHALL apply the snapshot atomically and SHALL reject or defer guild creation, challenge, tax and castle actions until the snapshot has been applied.

#### Scenario: Snapshot restores the world

- **GIVEN** a persisted guild with a counter of 42, a castle owner and a challenge bid
- **WHEN** TMSrv connects
- **THEN** it applies counter 42, the owner and the bid before guild actions are accepted

#### Scenario: New server receives defaults

- **GIVEN** a `(group, server)` with no rows
- **WHEN** its TMSrv connects for the first time
- **THEN** DBSrv returns a counter of 1, zero ownership and bids, a city tax of 10, and persists those defaults

#### Scenario: Action before the snapshot

- **GIVEN** a TMSrv that has not yet applied its snapshot
- **WHEN** a player attempts to create a guild or challenge a zone
- **THEN** the action is refused with a diagnostic and no state is written

#### Scenario: Failed snapshot keeps the gate closed

- **GIVEN** a game-server connection whose snapshot is rejected or cannot be built
- **WHEN** guild actions arrive
- **THEN** TMSrv keeps guild actions disabled and logs the failure

### Requirement: Revisioned durable updates

TMSrv SHALL send a complete, revisioned state update whenever guild state changes. DBSrv SHALL persist each accepted update in one transaction, SHALL ignore an update whose revision is not newer than the stored revision, and SHALL acknowledge the accepted revision. A failed write SHALL be reported to TMSrv, which SHALL keep the state dirty and retry without losing the previous committed state.

#### Scenario: Challenge bid persists

- **GIVEN** a running server with an applied snapshot
- **WHEN** a guild challenges a zone and the update is acknowledged
- **THEN** the new bid and challenger are in PostgreSQL and survive a restart

#### Scenario: Process death during a write

- **WHEN** DBSrv is terminated during a guild-state transaction
- **THEN** the database contains either the complete previous snapshot or the complete new snapshot, never a mixture

#### Scenario: Stale update is ignored

- **GIVEN** a stored revision of 7
- **WHEN** an update carrying revision 6 arrives
- **THEN** DBSrv leaves the stored state unchanged and reports the current revision

#### Scenario: Failed write is retried

- **GIVEN** a guild-state write that returns a database error
- **WHEN** TMSrv receives the failure acknowledgement
- **THEN** the state remains dirty and the next retry or mutation sends the full state again

### Requirement: Guild metadata, relations and names

DBSrv SHALL persist guild info (fame, clan and citizen), war and ally relations, guild-name overrides and the guild item-transfer map. Existing `_MSG_GuildInfo`, `_MSG_War` and `_MSG_GuildAlly` updates SHALL write through to the database. The `guilds.toml` pack SHALL remain the default name source; a database override SHALL win over the pack value and SHALL survive a restart or a pack reload.

#### Scenario: Fame survives a restart

- **GIVEN** a guild whose fame was changed by a war or quest
- **WHEN** DBSrv and TMSrv restart
- **THEN** the guild's fame, clan and citizen values are restored

#### Scenario: War and ally survive a restart

- **GIVEN** a guild at war and a guild with an ally
- **WHEN** both servers restart
- **THEN** TMSrv receives both relations from DBSrv

#### Scenario: Runtime guild name survives

- **GIVEN** a player creates a guild with a name not present in `guilds.toml`
- **WHEN** the server restarts or the 03:00 name refresh runs
- **THEN** the created name remains the displayed name

#### Scenario: Pack default is used without an override

- **GIVEN** a guild name present in `guilds.toml` and absent from the database
- **WHEN** TMSrv applies the guild names
- **THEN** the pack name is used

#### Scenario: Transfer mapping survives

- **GIVEN** a transferred guild item whose guild number was remapped
- **WHEN** DBSrv restarts
- **THEN** the remapped guild number still resolves to the same source guild

### Requirement: Legacy guild-state import

A migration operation SHALL import the legacy `GuildInfo`, `Guild_<group>_<server>.txt`, `Chall_<group>_<server>.txt` and `Trans.txt` files into the guild tables. It SHALL report every record as mapped, defaulted or rejected, SHALL support a dry run, SHALL fail when any record is rejected, SHALL refuse to overwrite existing guild rows unless replacement is requested, and SHALL produce deterministic output for the same input.

#### Scenario: Full legacy import

- **GIVEN** a legacy tree with guild info, guild counters, zone state, challenge bids and a transfer map
- **WHEN** the import runs
- **THEN** the database contains the same counters, owners, taxes, bids, relations and transfer mappings

#### Scenario: Missing optional file

- **GIVEN** a legacy tree without `Trans.txt`
- **WHEN** the import runs
- **THEN** it reports the transfer map as defaulted and imports the remaining state

#### Scenario: Invalid legacy record

- **GIVEN** a guild zone line with a value outside its accepted range
- **WHEN** the import runs
- **THEN** it reports the file, record and value, exits non-zero and does not claim success

#### Scenario: Re-run refuses to overwrite

- **GIVEN** a database already containing guild state
- **WHEN** the import runs again without replacement
- **THEN** it reports the existing rows rather than overwriting operator state

#### Scenario: Deterministic import

- **GIVEN** the same legacy input imported into two empty databases
- **WHEN** the stored rows are compared
- **THEN** they contain identical values

### Requirement: Derived GuildChamp export

`GuildChamp_<group>_<server>.txt` SHALL no longer be written as a side effect of guild state changes. DBSrv SHALL provide an on-demand export that renders the same city, guild-name and guild-mark view from the database.

#### Scenario: On-demand export

- **GIVEN** a database with castle owners and guild names
- **WHEN** the operator runs the export command
- **THEN** DBSrv writes the five city lines from the database without modifying guild state

#### Scenario: Normal operation writes no export

- **GIVEN** a running server
- **WHEN** a castle owner or tax changes
- **THEN** no `GuildChamp_*.txt` file is written automatically
