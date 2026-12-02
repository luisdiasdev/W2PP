# Tasks

## 1. Schema and repository

- [x] 1.1 Add migration 2 to `Code/storage/Schema.cpp` creating `guild_state`, `guild_zone`, `guild_info`, `guild_relation`, `guild_name` and `guild_transfer`; verify a fresh database and an upgrade from the current contract both start cleanly.
- [x] 1.2 Add guild records to `Code/storage/Records.h` and a `GuildRepository` in `Code/storage/` using the existing `Database`/`Transaction` helpers; verify load/save round-trips for every table.
- [x] 1.3 Add repository tests for group/server isolation, default rows, stale revisions and byte-exact guild names; verify no cross-server row is returned.
- [x] 1.4 Add constraint tests for zone range, tax range, guild-id range, relation kind and duplicate primary keys; verify each violation is rejected with a database error.

## 2. DBSrv ownership

- [x] 2.1 Replace `CReadFiles::ReadGuildInfo`/`WriteGuildInfo` with `GuildRepository` load/save; verify `Common/GuildInfo` is neither read nor written at runtime.
- [x] 2.2 Load guild state for the selected group at DBSrv boot; fail startup with a diagnostic naming the group and table when the load fails.
- [x] 2.3 Persist `_MSG_GuildInfo`, `_MSG_War` and `_MSG_GuildAlly` through the repository; verify each update survives a DBSrv restart.
- [x] 2.4 Persist guild names and the transfer map through the repository; verify `Trans.txt` is no longer read or written.
- [x] 2.5 Replace `_MSG_GuildZoneReport`/`_MSG_GuildReport` with state snapshot/update handling and derive `ChargedGuildList` from `guild_zone`; verify no obsolete report path remains.
- [x] 2.6 Add a dirty-write retry loop for failed repository writes; verify a temporary database failure is retried and the previous committed row remains intact.

## 3. Startup synchronization

- [x] 3.1 Add `_MSG_GuildStateSnapshot`, `_MSG_GuildStateReady`, `_MSG_GuildStateUpdate` and `_MSG_GuildStateAck` to `Code/Basedef.h`, including a `_MSG_GuildName` carrier for overrides.
- [x] 3.2 Send the snapshot, existing guild info/relations/names and the ready marker after `_MSG_DBSetIndex`; verify a connecting TMSrv receives every row for its `(group, server)`.
- [x] 3.3 Add a TMSrv staging buffer and `GuildStateReady` flag; apply the snapshot atomically on the ready marker and discard it if the connection drops early.
- [x] 3.4 Gate guild creation, challenge, tax purchase and castle actions on `GuildStateReady`; verify each action is refused with a diagnostic before the snapshot and allowed after it.
- [x] 3.5 Verify a new `(group, server)` receives counter 1, zero ownership/bids and tax 10, and that those defaults are persisted before the first guild action.

## 4. Runtime mutation, revisions and retry

- [x] 4.1 Add `MarkGuildStateDirty`/`SendGuildStateUpdate` on TMSrv and wire guild creation, challenge, tax/charge/clan/victory changes and castle/weekly resets to it.
- [x] 4.2 Implement DBSrv revision checks and acknowledgements; verify a stale update is ignored and the current revision is returned.
- [x] 4.3 Implement TMSrv retry for failed acknowledgements; verify the full state is resent without losing the last successful revision.
- [x] 4.4 Persist `GuildCounter` before a guild creation completes; verify two servers in one group cannot allocate the same identifier and a restart resumes from the stored value.
- [x] 4.5 Add tests for challenge bids, castle ownership, tax changes and weekly resets surviving a restart.

## 5. Guild names and derived export

- [x] 5.1 Apply `guild_name` overrides after `guilds.toml` on boot, `readguildname` and the 03:00 refresh; verify a runtime-created name survives both.
- [x] 5.2 Send a new guild name to DBSrv during creation and include it in later snapshots; verify the pack value is used when no override exists.
- [x] 5.3 Add the DBSrv `exportguildchamp <path>` command and generate the five city lines from database state; verify normal guild changes write no `GuildChamp` file.
- [x] 5.4 Remove `CReadFiles::WriteGuild` and the `GuildChamp` side effect from TMSrv; verify the old path is gone.

## 6. Legacy import

- [x] 6.1 Extend `dbimport` with `--guild-state <dir>` reading `GuildInfo`, `Guild_<group>_<server>.txt`, `Chall_<group>_<server>.txt` and `Trans.txt`; verify a full fixture imports every record.
- [x] 6.2 Report each record as mapped, defaulted or rejected, support `--dry-run` and `--report`, and fail when any record is rejected.
- [x] 6.3 Refuse to overwrite existing guild rows unless `--replace` is given; verify a second run reports the existing rows.
- [x] 6.4 Verify the imported counters, zones, bids, guild info, relations and transfer mappings reproduce the legacy effective state.
- [x] 6.5 Verify missing optional files are reported as defaulted and malformed lines are rejected with file, record and value.

## 7. TMSrv cutover and file removal

- [x] 7.1 Remove `ReadGuild`, `WriteGuild`, `ReadChallanger`, `WriteChallanger`, `GUILD_PATH`, `CHALL_PATH` and `GUILDCHAMP_PATH`; verify no runtime guild file remains.
- [x] 7.2 Replace every `WriteGuild`/`WriteChallanger` call site with a state update or an immediate dirty mark; verify behavior is unchanged except durability.
- [x] 7.3 Replace the `readguild`/`reloadguild` commands with a state resync (`reloadguildstate`) and document the command list.
- [x] 7.4 Verify a TMSrv boot with no guild files starts and receives its state entirely from DBSrv.

## 8. Documentation and verification

- [x] 8.1 Update `docs/operations.md` with the guild tables, per-group/server scoping, snapshot/readiness behavior, `reloadguildstate`, `exportguildchamp` and the `dbimport --guild-state` cutover.
- [x] 8.2 Remove `GuildInfo`, `Guild_*.txt`, `Chall_*.txt` and `Trans.txt` from the runtime tree and list them as import-only inputs.
- [x] 8.3 Add an integration test that starts DBSrv and TMSrv, creates a guild, challenges a zone, changes tax, restarts both and verifies the state is identical.
- [x] 8.4 Run the full pass: both preset builds, unit tests, database integration tests, smoke tests, `dbimport --guild-state --dry-run` and the guild restart scenario; verify no failures or unexpected skips.

## Workflow follow-up

- Archive the change after review.
- Verify the archived `storage/guild-state` spec and `docs/operations.md` agree.
- Keep the TMSrv admin/MAC change separate.
