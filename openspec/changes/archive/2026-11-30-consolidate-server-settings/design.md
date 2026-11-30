# Design

## Context

See `proposal.md` for motivation and `specs/config/server-settings/spec.md` for the behavior contract.

Current constraints that shape the approach:

- Both hosts already call `platform::SetWorkingDirectoryToExecutable()`, so a single relative `settings.toml` resolves consistently on Windows and Linux.
- Legacy readers are synchronous and execute before any listener or database connection. DBSrv reads `Config.txt` before `InitStorage`; TMSrv reads `gameconfig.txt`, `LevelItem.txt`, content and `localip.txt`/`serverlist.txt` before the DB link starts.
- Several settings are mutated at runtime and written back: `Sapphire` in DBSrv (`WriteConfig`), and the admin-tunable `gameconfig` values in TMSrv (`RefreshStatus(1)` → `WriteGameConfig`).
- The codebase is 32-bit x86/i386, compiled with `/permissive`-style MSVC settings and legacy layout flags, and has no JSON/TOML dependency today.
- `storage::StorageConfig` is the narrow struct `Database` and `AccountRepository` consume; changing its population is cheaper than changing those callers.
- `dbimport` reads PostgreSQL settings from the legacy `--source/Config.txt` and `--legacy-export` writes a legacy `Config.txt` for rollback to the previous binary.

## Goals / Non-Goals

**Goals:**

- One operator-owned `settings.toml` with typed, validated sections and one loader shared by both servers.
- A hard cutover: the servers stop reading the legacy settings files entirely.
- A one-time migration tool that makes the cutover reversible at the filesystem level (legacy files are read, never modified).
- Runtime-mutable values persisted separately from operator settings.
- Unit-testable parsing/validation independent of the legacy ABI headers.

**Non-Goals:**

- Content consolidation (items, mobs, NPC generators, rates, language).
- Moving `Admin.txt`/`Mac.txt` allowlists, or guild/challenge/ranking/transfer state.
- Changing the PostgreSQL schema, player data model or the framed protocol.
- A generic environment-override mechanism for every key; only documented overrides are added.

## Decisions

### D1. TOML as the settings format

Use TOML for `settings.toml` and `runtime.toml`.

Rationale: the files are operator-edited, small and contain Windows paths and string values; TOML supports comments and literal strings without JSON escaping, and has no YAML-style implicit typing ambiguity. The chosen parser is `tomlplusplus` from vcpkg (header-only, C++17, 32-bit-friendly).

Alternatives considered: JSON (no comments, escaping noise for paths; better suited to the later content pack); YAML (heavier 32-bit dependency, ambiguous scalars, more parser surface). A hand-written parser was rejected: the value is validation and diagnostics, not avoiding a dependency.

### D2. One document with sections, not per-process files

`settings.toml` contains `config_version`, `[server_list]`, `[dbsrv]` and `[tmsrv]`. Each process reads the whole document and validates only its own required sections; the shared `server_list` is parsed by both.

Rationale: the server list is genuinely shared, and one file matches the operator request and removes the current cross-file drift. Per-process files plus an include would reintroduce a second file to keep in sync.

Alternatives considered: `settings.dbsrv.toml` + `settings.tmsrv.toml` (rejected for drift); a directory of section files (rejected as more ceremony than the data warrants).

### D3. A dedicated `w2pp_config` library with an immutable snapshot

Add `Code/config/` compiled as `w2pp_config` and linked `PUBLIC` by `w2pp_core`:

- `Settings` — typed structs for server list, DBSrv and TMSrv sections.
- `Load(path, env, result)` — parse, validate, apply precedence, return a filled snapshot or the first diagnostic.
- `ApplyToLegacyGlobals(settings)` — a thin adapter that copies values into the existing globals (`LocalIP`, `ServerIndex`, `Sapphire`, `BILLING`, `PARTY_DIF`, …) so gameplay code is untouched.

The library does not include `Basedef.h`, which keeps its tests independent of the legacy ABI and avoids pulling the 32-bit layout flags into parser tests.

`storage::StorageConfig` remains the struct consumed by `Database`/`AccountRepository`; DBSrv fills it from the snapshot instead of `LoadStorageConfig`.

Alternatives considered: putting the loader in `Basedef.cpp` (untestable in isolation, grows an already large unit); rewriting call sites to take a settings parameter (broad, risky, no behavioral gain).

### D4. Hard cutover with a read-only migration tool

`settings-migrate` reads a legacy runtime tree and writes `settings.toml` plus `runtime.toml`. It never deletes or rewrites legacy files, refuses to overwrite an existing settings document, and prints a per-key report of `mapped`, `defaulted` and `rejected` entries. Any `rejected` entry makes it exit non-zero.

Rationale: hard cutover removes the dual-read code path and the bugs it preserves. The tool supplies the one-time conversion and keeps rollback trivial: stop the new binaries and start the previous ones against the untouched legacy tree.

The tool also handles the unrepresentable legacy value — the redirect client password — by reporting that it must be supplied through `W2PP_REDIRECT_PASSWORD`.

Alternatives considered: dual-read for one release (rejected by the selected migration strategy, and it would keep `WriteConfig`/`WriteGameConfig` alive); an in-place rewrite of the legacy files (rejected: destructive and unverifiable).

### D5. Runtime overrides in a separate, atomically written file

`runtime.toml` is owned by each server and holds only values the server changes: `Sapphire` for DBSrv, and the tunable `gameconfig` fields for TMSrv. On boot the server loads `settings.toml`, then overlays `runtime.toml` if present. Writes go to a temporary file in the same directory followed by a rename, so a crash leaves the previous complete file.

Rationale: `settings.toml` must remain operator-owned and byte-stable. Writing it back would destroy comments, fight concurrent edits and make validation meaningless mid-run. A DB-backed store is attractive but TMSrv has no SQL link and the change is deliberately settings-only; the runtime file can be moved to PostgreSQL with the later catalog work.

Alternatives considered: persist runtime values in PostgreSQL (deferred; expands scope and boot ordering); write settings back (rejected); keep `Config.txt`/`gameconfig.txt` purely as state files (rejected: leaves two formats and the confusing legacy names).

### D6. Precedence and secrets

Resolution order: built-in defaults → `settings.toml` → documented environment variables. Existing names are preserved (`W2PP_PG_*`, `W2PP_BCRYPT_COST`, `W2PP_AUTH_*`), and `W2PP_REDIRECT_PASSWORD` is added.

The PostgreSQL password and the redirect client password are never read from the settings document. The migration tool reports a legacy redirect password as requiring the environment variable.

Rationale: keeps the existing container workflow and the non-disclosure contract; avoids inventing a second secret mechanism.

### D7. Validation mirrors the legacy bounds in one table

Each key is declared once with a type, a default, a required flag and a range or enumeration. The loader walks the parsed document against that table, rejects unknown keys, and reports the first failure with the key path, line/column and accepted range. `--check-settings` calls the same function and performs no I/O beyond reading the document.

The bounds are the ones the legacy readers enforced, including: port 1–65535, BCrypt cost 10–14, auth failures 1–1000, lockout 0–31536000, connect timeout 1–3600, statement/lock timeouts 1–3600000, party bonus 50–200, drop bonus 0–9999, and the per-server record counts.

Alternatives considered: validate ad hoc in each reader (rejected: the current failure mode); accept unknown keys with a warning (rejected by the spec).

### D8. Path and case handling

Settings paths are resolved once, relative to the executable directory, with a single canonical name. The legacy `../../Common`/`../../TMSRV/Run` fallbacks are not used for settings. `Admin.txt` and `Mac.txt` keep their existing resolution until the allowlist follow-up.

### D9. `dbimport` configuration

`dbimport` stops deriving PostgreSQL settings from `--source/Config.txt`. It accepts `--settings <path>` (default `./settings.toml`) or the environment overrides. `--legacy-export` continues to write a legacy `Config.txt` containing only `Sapphire` plus `LastCapsule`, because the rollback target is the previous binary, not the new one.

Rationale: the importer is part of the cutover runbook and must not depend on a file the new runtime no longer maintains, while the export side must stay compatible with the old binary.

### D10. Test strategy

- `tests/config/SettingsTests.cpp`: valid parse, defaults, each range boundary, unknown key, missing section, version rejection, env precedence, server-list matching (including loopback), secret non-disclosure.
- Golden migration test: a fixture legacy tree → `settings-migrate` → load → assert effective values match the legacy semantics.
- Runtime override test: write, reload, simulate an interrupted write, confirm settings are unchanged.
- Integration scripts (`tmsrv_smoke.ps1`, `dbsrv_loopback.ps1`, `dbsrv_db_paths.ps1`, `dbsrv_db_smoke.ps1`, `posix_smoke.sh`) generate `settings.toml` instead of the legacy files, and cover `--check-settings`.

## Risks / Trade-offs

- **32-bit TOML dependency** → `tomlplusplus` is header-only and the settings model uses only integers, booleans and strings (no floating point), avoiding the `-malign-double`/Catch2 class of layout mismatch. Add a configure-time spike for both triplets before the loader work.
- **Hard cutover operator friction** → ship `settings-migrate`, `--check-settings`, a documented sample and startup errors that name the file/key/range; keep the legacy tree untouched so rollback is a binary swap.
- **Runtime overrides with two servers sharing a directory** → document one runtime directory per process; the legacy `gameconfig.txt` had the same last-writer-wins hazard. A lock or per-process filename is a follow-up if co-located trees are required.
- **Secret migration for redirect** → the password moves to `W2PP_REDIRECT_PASSWORD`; the migration report makes the omission explicit, and a missing variable with redirect enabled fails startup rather than silently connecting without credentials.
- **`Sapphire` semantics** → it is loaded from `runtime.toml` before the first game-server accept and saved on change; a test covers the admin change → restart path.
- **Untouched legacy allowlists** → `Admin.txt`/`Mac.txt` and the `../../DBSRV/Run` path divergence remain; this change removes the settings-file part of the divergence only. Record as an explicit follow-up candidate.

## Migration Plan

1. Land `w2pp_config`, the loader tests and `settings-migrate`; keep the legacy readers until the server wiring is switched in the same change series.
2. Wire DBSrv: load `settings.toml` → fill `StorageConfig` → `InitStorage`; load/save `runtime.toml` for `Sapphire`; remove `ReadConfig`/`WriteConfig`.
3. Wire TMSrv: load `settings.toml` → apply globals → load `runtime.toml`; replace the `gameconfig` reader, `localip` lookup and billing reader; keep the server-list derivation from the shared section.
4. Update `dbimport`, the integration scripts and `docs/operations.md`.
5. Operator cutover: run `settings-migrate` against the runtime tree, set `W2PP_REDIRECT_PASSWORD` if redirect is used, run `--check-settings` for both binaries, then start the new binaries.
6. Rollback: stop the new binaries and start the previous binaries; the legacy files were not modified. `settings.toml`/`runtime.toml` can remain in place unused.
