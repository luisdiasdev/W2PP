# Design

## Context

See `proposal.md` for motivation and `specs/storage/guild-state/spec.md` for the behavior contract.

The legacy state is spread over five files and two processes:

| State | Current owner | Current store |
|---|---|---|
| `GuildCounter`, `g_pGuildZone[5]` | TMSrv | `Common/Guild_<group>_<server>.txt` |
| `pChallangerMoney[5]` | TMSrv | `Common/Chall_<group>_<server>.txt` |
| `GuildInfo[65536]` (fame/clan/citizen) | DBSrv | `Common/GuildInfo` (whole array) |
| `g_pGuildWar[65536]`, `g_pGuildAlly[65536]` | DBSrv | memory only |
| `TransGuildConn/Index` | DBSrv | `Trans.txt` |
| Runtime guild names | TMSrv | memory only |
| `GuildChamp_<group>_<server>.txt` | TMSrv | derived export |

DBSrv already pushes `GuildInfo`, war and ally state to a connecting game server (`DBSrv/App.cpp:283-293`), and TMSrv already receives `_MSG_GuildInfo`/`_MSG_War`/`_MSG_GuildAlly` in `ProcessDBMessage.cpp`. The new state snapshot follows the same pattern.

## Goals / Non-Goals

**Goals:**

- One authoritative store for all guild state, owned by DBSrv.
- PostgreSQL persistence with transactional writes and restart safety.
- Startup synchronization to TMSrv, scoped per `(group, server)` like the legacy files.
- A revisioned update protocol with acknowledgement and retry.
- A one-time import for existing worlds.
- No TMSrv database connection.

**Non-Goals:**

- Making zone ownership group-wide instead of per game server; this change preserves the legacy `(group, server)` scoping.
- Changing guild IDs, guild creation pricing or battle rules.
- Removing the TMSrv admin/MAC paths (separate change).
- Moving `guilds.toml` static names into the database; the pack remains the default source.

## Decisions

### D1. DBSrv is the only guild-state writer

DBSrv owns the PostgreSQL repository and all guild reads/writes. TMSrv keeps its in-memory arrays, applies snapshots and sends updates, but never opens a database connection. This follows the existing account/character ownership boundary and keeps DBSrv the only process that knows the schema.

TMSrv must not treat a failed snapshot as “empty state”. Until a snapshot is applied it keeps guild actions disabled and retries on the next DB reconnect.

### D2. Scope matches the legacy files

- `guild_state`, `guild_zone`: primary key `(group_id, server_id)` / `(group_id, server_id, zone_id)`.
- `guild_info`, `guild_relation`: primary key `(group_id, guild_id)` / `(group_id, guild_id, kind)`. The guild identifier already embeds the game-server index (`ServerIndex * MAX_GUILD + counter`).
- `guild_name`: primary key `(group_id, server_id, guild_id)`.
- `guild_transfer`: primary key `(group_id, sequence)`.

`group_id` is DBSrv's selected server group (`ServerIndex` in DBSrv) and `server_id` is the game-server slot from the connection, which is also the value sent in `_MSG_DBSetIndex`.

### D3. Schema

Add migration 2 to `Code/storage/Schema.cpp`:

```sql
CREATE TABLE guild_state (
    group_id integer NOT NULL,
    server_id integer NOT NULL,
    guild_counter integer NOT NULL DEFAULT 1,
    revision bigint NOT NULL DEFAULT 0,
    updated_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (group_id, server_id)
);

CREATE TABLE guild_zone (
    group_id integer NOT NULL,
    server_id integer NOT NULL,
    zone_id smallint NOT NULL CHECK (zone_id BETWEEN 0 AND 4),
    charge_guild integer NOT NULL DEFAULT 0,
    challenge_guild integer NOT NULL DEFAULT 0,
    city_tax smallint NOT NULL DEFAULT 10 CHECK (city_tax BETWEEN 0 AND 20),
    clan smallint NOT NULL DEFAULT 0,
    victory smallint NOT NULL DEFAULT 0,
    challenge_money integer NOT NULL DEFAULT 0,
    PRIMARY KEY (group_id, server_id, zone_id)
);

CREATE TABLE guild_info (
    group_id integer NOT NULL,
    guild_id integer NOT NULL CHECK (guild_id BETWEEN 0 AND 65535),
    fame smallint NOT NULL DEFAULT 0,
    clan smallint NOT NULL DEFAULT 0,
    citizen smallint NOT NULL DEFAULT 0,
    PRIMARY KEY (group_id, guild_id)
);

CREATE TABLE guild_relation (
    group_id integer NOT NULL,
    guild_id integer NOT NULL CHECK (guild_id BETWEEN 0 AND 65535),
    kind smallint NOT NULL CHECK (kind IN (0, 1)), -- 0 war, 1 ally
    target_guild integer NOT NULL,
    PRIMARY KEY (group_id, guild_id, kind)
);

CREATE TABLE guild_name (
    group_id integer NOT NULL,
    server_id integer NOT NULL,
    guild_id integer NOT NULL,
    name bytea NOT NULL,
    PRIMARY KEY (group_id, server_id, guild_id)
);

CREATE TABLE guild_transfer (
    group_id integer NOT NULL,
    sequence integer NOT NULL,
    source_conn integer NOT NULL,
    source_guild integer NOT NULL,
    PRIMARY KEY (group_id, sequence)
);
```

`guild_name.name` is `bytea` because guild names are fixed-length legacy byte strings; normalizing them to text risks encoding loss.

A `GuildRepository` in `Code/storage/` wraps these tables with `LoadGroup`, `LoadServer`, `SaveState`, `SaveInfo`, `SaveRelation`, `SaveName`, `LoadTransfers`, `SaveTransfer` and the import operations. It shares `Database` and the existing transaction helper with `AccountRepository`.

### D4. Snapshot and update protocol

Add three fixed-size messages in `Code/Basedef.h` (IDs to be chosen from the free values; flags in the same style as `_MSG_GuildInfo`):

- `_MSG_GuildStateSnapshot` (`DB2GAME`): begins a snapshot and carries `group`, `server`, `revision`, `guild_counter`, the five `guild_zone` rows and the five challenge bids.
- `_MSG_GuildStateReady` (`DB2GAME`): ends the snapshot. Existing `_MSG_GuildInfo`, `_MSG_War`, `_MSG_GuildAlly` and a new `_MSG_GuildName` are sent between the two.
- `_MSG_GuildStateUpdate` (`GAME2DB`): a complete revisioned state update for one `(group, server)`.
- `_MSG_GuildStateAck` (`DB2GAME`): accepted revision or failure reason.

Sequence on connect:

1. DBSrv sends `_MSG_DBSetIndex` as today.
2. DBSrv sends `_MSG_GuildStateSnapshot`.
3. DBSrv sends every non-default `_MSG_GuildInfo`, `_MSG_War`, `_MSG_GuildAlly` and `_MSG_GuildName` row for that group/server.
4. DBSrv sends `_MSG_GuildStateReady`.
5. TMSrv applies the staged snapshot atomically and sets `GuildStateReady`.

TMSrv stages snapshot rows instead of mutating live arrays directly, so a partially received snapshot cannot leak into gameplay. If the connection drops before `_MSG_GuildStateReady`, the staged data is discarded and the gate stays closed.

`_MSG_GuildZoneReport`/`_MSG_GuildReport` become redundant. `ChargedGuildList` is derived in DBSrv from the `guild_zone` rows and sent only as part of the snapshot or a normal update, not as a separate report.

### D5. Revisions, persistence and retry

Each `(group, server)` has a `revision` in `guild_state`. TMSrv increments the revision and sends a full `_MSG_GuildStateUpdate` after every mutation of the counter, zones or challenge bids. Why a full row set: it is small (11 integers), idempotent, and avoids a delta ordering bug.

DBSrv writes the update in one transaction. It accepts the update only when `revision > stored_revision`; otherwise it replies with the current revision and leaves the row unchanged. A successful write returns `_MSG_GuildStateAck` with the accepted revision. A failed write returns a failure result; TMSrv keeps the state dirty and resends the full update on the next mutation or the retry tick.

Guild info, war/ally, names and transfers use the existing messages (`_MSG_GuildInfo`, `_MSG_War`, `_MSG_GuildAlly`, new `_MSG_GuildName`, transfer updates) and are written through to the repository. DBSrv keeps a small dirty set and retries failed writes on its timer; a write is never silently dropped.

`GuildCounter` creation is part of the state update: TMSrv increments the counter, sends the new state, and only then completes the guild creation flow that relies on the counter. This prevents two servers in the same group from reusing an identifier and keeps the counter durable across restarts.

### D6. Guild names: pack default plus database override

`guilds.toml` remains the default name source. `guild_name` rows are overrides created at runtime. `ApplyGuilds`/`ApplyClientGuilds` continue to load the pack, then TMSrv applies the override rows received in the snapshot. `readguildname` and the 03:00 `BASE_InitializeGuildName()` refresh reapply the pack and then the overrides, rather than wiping runtime names.

A guild creation writes the name to `g_pGuildName`, sends `_MSG_GuildName` to DBSrv, and the override is included in the next snapshot. A missing override falls back to the pack value, matching the existing behavior for admin-curated names.

### D7. Startup defaults and failure behavior

A `(group, server)` with no rows is initialized with `guild_counter = 1`, zero ownership/bids/relations, and `city_tax = 10` (the legacy clamp value). DBSrv persists those defaults when it first serves the server, so a later restart returns the same row.

If DBSrv cannot load guild state at boot, startup fails with a diagnostic naming the group and the failing table/query. If a write fails at runtime, the error is logged with group/server and the dirty retry loop keeps the previous committed state intact. TMSrv does not apply defaults on a failed snapshot.

### D8. Legacy import

Extend `dbimport` with `--guild-state <dir>` and reuse its reporting/dry-run style:

- Read `GuildInfo` (binary `STRUCT_GUILDINFO[65536]`), `Guild_<group>_<server>.txt`, `Chall_<group>_<server>.txt` and `Trans.txt` from the supplied directory.
- `Guild_*.txt` maps to `guild_state` and `guild_zone` for the group/server in the file name.
- `Chall_*.txt` maps to `guild_zone.challenge_money`.
- `GuildInfo` maps to `guild_info` for the group.
- `Trans.txt` maps to `guild_transfer` for the group.
- Missing optional files are reported as defaulted; malformed or out-of-range records are rejected and make the run fail.
- `--dry-run`, `--replace`, `--report` behave like the account importer. Without `--replace`, existing guild rows cause the run to refuse to overwrite.
- Output order is deterministic (group, server, zone, guild, sequence).

The import does not create guild-name overrides; legacy runtime names were never persisted, so `guilds.toml` remains the source for existing names.

### D9. Derived GuildChamp export

Remove `CReadFiles::WriteGuild` and its `GuildChamp_*.txt` side effect. Add a DBSrv console command (`exportguildchamp <path>`) that renders the five city lines from `guild_zone` plus the persisted/pack guild names. It runs on demand and never mutates state; normal guild changes write no file.

## Risks / Trade-offs

- **Database becomes a runtime dependency for guild writes.** DBSrv already requires PostgreSQL at boot; a runtime outage now delays guild persistence. The dirty/retry path keeps the game running and the last committed state intact, but operators must monitor DB health.
- **Snapshot ordering.** A snapshot that arrives before `_MSG_GuildStateReady` must not affect live actions. The staging buffer and readiness gate are mandatory; skipping them would reintroduce the partial-state bugs.
- **Per-server scoping is preserved, not fixed.** The change keeps the legacy `(group, server)` split, so two game servers in one group can still hold different zone copies. Making zones group-wide is a separate semantic change.
- **Guild names are now stateful.** The pack remains the default, but operators must understand that the database override wins and that resetting a name requires deleting the override.
- **Message growth.** The snapshot includes existing `GuildInfo`/relation/name rows; the protocol sends them one per row, so no single packet grows with the guild count.
- **Import scope.** The importer must handle legacy Windows text encodings and malformed lines; rejection must be loud rather than silently zeroing state.

## Migration Plan

1. Add migration 2 and `GuildRepository`; verify a fresh database and an upgrade from contract 1.
2. Add the snapshot/update/ack messages and DBSrv load/persist paths; keep the legacy files untouched.
3. Add `dbimport --guild-state` and verify it against the example tree.
4. Cut over TMSrv: apply the snapshot, gate guild actions, replace file writes with updates, remove `ReadGuild`/`WriteGuild`/challenge file IO.
5. Apply the guild-name overlay and remove the 03:00 wipe.
6. Run the import on the production tree, then start the new binaries. The legacy files stay in place for rollback.
7. Rollback is the previous binaries plus the untouched legacy files; the new tables are additive and can remain.

## Open Questions Resolved by This Design

- **Per-server or group-wide zones?** Per `(group, server)`, matching the legacy files.
- **Do guild names move to the pack or the database?** The pack stays the default; runtime names are database overrides.
- **Does `GuildChamp` stay?** It becomes an on-demand database export.
- **Does TMSrv connect to PostgreSQL?** No; DBSrv remains the only database client.
