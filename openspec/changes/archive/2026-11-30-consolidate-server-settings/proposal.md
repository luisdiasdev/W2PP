# Proposal

## Why

Both servers read their deployment settings from a scattered set of legacy text files (`Config.txt`, `gameconfig.txt`, `localip.txt`, `serverlist.txt`, `biserver.txt`, `redirect.txt`) written in five ad-hoc grammars. The failure modes are already observable: `DBSrv::WriteConfig()` truncates `Config.txt` to a single `Sapphire` line on shutdown and on a Sapphire change, silently discarding every documented `Pg*`/`BcryptCost`/`Auth*` key; TMSrv looks for `../../DBSRV/Run/Admin.txt` while DBSrv reads `Admin.txt` beside its executable, which diverges on case-sensitive filesystems; and every malformed line fails with a bare `return` or a message that does not name the file, key or accepted range.

The project has just moved all player persistence to PostgreSQL and now has a reusable database, migration and test harness. This is the moment to give operators one validated, typed settings file and one predictable precedence model, before content consolidation builds on top of it.

## What Changes

- Add a single `settings.toml` per runtime tree with sections for `server_list`, `dbsrv` (PostgreSQL, security, redirect) and `tmsrv` (local address, billing, game rules).
- Add a shared `config` module in `w2pp_core` that parses, validates and exposes the settings as a typed snapshot. Validation rejects unknown keys, out-of-range values and missing required sections with a diagnostic naming the file, key and accepted range.
- Replace the legacy readers in `Code/DBSrv/App.cpp`, `Code/DBSrv/Server.cpp`, `Code/TMSrv/App.cpp`, `Code/TMSrv/Server.cpp`, `Code/TMSrv/CReadFiles.cpp` and `Code/storage/StorageConfig.cpp` with the new loader.
- **BREAKING** — the servers no longer read `Config.txt`, `gameconfig.txt`, `localip.txt`, `serverlist.txt`, `biserver.txt` or `redirect.txt` as settings. `Config.txt` is no longer created, read or rewritten by DBSrv; `gameconfig.txt` is no longer created or rewritten by TMSrv.
- Move values the servers mutate at runtime (`Sapphire`, and the admin-tunable `gameconfig` values) out of the settings file into a server-owned, atomically written `runtime.toml`. Settings stay operator-owned and read-only; runtime overrides are applied on top at boot.
- Add a `settings-migrate` tool that converts a legacy runtime tree into `settings.toml` plus `runtime.toml`, reporting every key it mapped, defaulted or rejected.
- Keep environment overrides for PostgreSQL and security settings under the existing `W2PP_PG_*`, `W2PP_BCRYPT_COST` and `W2PP_AUTH_*` names, and add `W2PP_REDIRECT_PASSWORD` so the redirect credential can stay out of the file.
- Add a `--check-settings` startup mode that validates the file without binding a listener or connecting to the database.
- Update `docs/operations.md`, the runtime-tree documentation and the integration scripts to the new files.

Out of scope: content data (items, mobs, NPC generators, rates, language), allowlists that the game server rewrites (`Admin.txt`, `Mac.txt`), mutable guild/challenge/ranking/transfer state, and any PostgreSQL schema change.

## Capabilities

### New Capabilities

- `config/server-settings`: one validated TOML settings file and one loader for both servers, with a defined precedence order, strict validation, explicit server-list semantics, runtime overrides kept separate from operator settings, and a migration path from the legacy files.

### Modified Capabilities

- `storage/account-persistence`: the "Database configuration and startup validation" requirement changes its configuration source from `Config.txt` to the settings file, while keeping environment overrides and the fail-closed startup behavior.

## Impact

- New: `Code/config/` (settings model, TOML parser adapter, validation, runtime overlay), `Code/tools/settings_migrate.cpp`, `tests/config/`.
- Changed: `Code/DBSrv/App.cpp`, `Code/DBSrv/Server.cpp`, `Code/DBSrv/CFileDB.cpp`, `Code/TMSrv/App.cpp`, `Code/TMSrv/Server.cpp`, `Code/TMSrv/CReadFiles.cpp`, `Code/storage/StorageConfig.{h,cpp}`, `Code/tools/dbimport.cpp`.
- Build: `CMakeLists.txt` (new static library, test target, CLI target), `vcpkg.json` (TOML parser dependency).
- Tests: `tests/integration/tmsrv_smoke.ps1`, `dbsrv_loopback.ps1`, `dbsrv_db_paths.ps1`, `dbsrv_db_smoke.ps1`, `posix_smoke.sh`.
- Docs: `docs/operations.md`, `docs/storage-schema.md` (configuration-source note).
- Operator impact: a hard cutover. Existing trees must run `settings-migrate` once; servers refuse to start when `settings.toml` is missing or invalid.
