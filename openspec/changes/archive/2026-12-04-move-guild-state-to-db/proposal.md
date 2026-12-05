# Proposal

## Why

Guild state is split across two processes and four persistence mechanisms, and none of them are loaded reliably:

- TMSrv owns `GuildCounter`, the five `g_pGuildZone` rows and `pChallangerMoney` in `Common/Guild_<group>_<server>.txt` and `Common/Chall_<group>_<server>.txt`.
- DBSrv owns `GuildInfo[65536]` in the binary `Common/GuildInfo` file, and holds `g_pGuildWar`/`g_pGuildAlly` only in memory.
- DBSrv owns the guild item-transfer map in `Trans.txt`.
- Runtime-created guild names live only in `g_pGuildName`; the 03:00 guild-name refresh and `readguildname` rebuild it from `guilds.toml` and discard them.

The headless migration dropped the legacy `CReadFiles::CReadFiles()` boot call. `ReadGuild` and `ReadChallanger` now have no boot call site, while shutdown still calls `WriteGuild`. A restart therefore overwrites the real counter and castle/tax ownership with zeros, `GuildCounter == 0` blocks guild creation (`_MSG_MessageWhisper.cpp:191`) and guild medals (`_MSG_Buy.cpp:186`), and challenge bids reset to zero. Each game server also writes its own state file even though zone ownership is a group-wide concept.

This change makes DBSrv the single owner of guild world state in PostgreSQL and synchronizes TMSrv at startup, so TMSrv continues to need no database connection.

## What Changes

- Add a `storage/guild-state` capability: PostgreSQL tables for guild counters, zones, challenge bids, guild info, war/ally, name overrides and the guild transfer map, with a repository and migration.
- DBSrv SHALL load guild state at boot, persist every guild mutation transactionally, and serve a per-`(group, server)` snapshot when a game server connects.
- TMSrv SHALL apply that snapshot atomically before guild actions are allowed; it SHALL send revisioned state updates on guild creation, challenge, tax/charge/clan/victory changes and castle/weekly resets, and retry failed updates.
- Remove TMSrv's `ReadGuild`, `WriteGuild`, `ReadChallanger`, `WriteChallanger`, `GUILD_PATH`, `CHALL_PATH`, `GUILDCHAMP_PATH` and all runtime reads/writes of `Guild_*.txt`, `Chall_*.txt`, `GuildInfo` and `Trans.txt`.
- Persist guild names as database overrides over the `guilds.toml` defaults, so runtime-created names survive restarts and the 03:00 refresh no longer wipes them.
- Add a one-time `dbimport --guild-state <dir>` import for the legacy files, with dry-run, reporting, deterministic output and refusal to overwrite existing rows.
- Replace the `GuildChamp_<group>_<server>.txt` side effect with an on-demand DBSrv export generated from the database.
- **BREAKING**: the legacy guild files are no longer read or written at runtime; an operator must run the guild-state import before starting the new binaries against an existing world.

Out of scope: the TMSrv admin/MAC cleanup (separate change), content-pack changes, and any change to how guild IDs embed the game-server index.

## Capabilities

### New Capabilities

- `storage/guild-state`: authoritative PostgreSQL persistence, per-group/server scoping, startup synchronization, revisioned updates, legacy import and derived export.

### Modified Capabilities

None.

## Impact

- New: `Code/storage/GuildRepository.*`, guild records in `Code/storage/Records.h`, migration SQL and tests.
- Changed: `Code/storage/Schema.cpp` (migration 2), `Code/DBSrv/{App,CFileDB,Server,CReadFiles}.*`, `Code/TMSrv/{App,Server,CReadFiles,ProcessDBMessage,imple}.cpp`, guild message handlers, `Code/Basedef.h` (message structs and flags), `Code/tools/dbimport.cpp`, `CMakeLists.txt`.
- Docs: `docs/operations.md` runtime tree, database schema, guild state and import/export commands.
- Operator impact: run `dbimport --guild-state` once, then cut over; keep the legacy files for rollback.
- Database impact: new tables and migration 2; no account or character schema changes.
