# Tasks

## 1. Dependency and scaffolding

- [ ] 1.1 Add the TOML parser port to `vcpkg.json` and verify a clean configure/build succeeds for the Windows x86 and Linux i386 presets.
- [ ] 1.2 Create `Code/config/` with the settings model header and an empty loader skeleton, add a `w2pp_config` static target, and link it `PUBLIC` from `w2pp_core`; verify both server targets still build and list `w2pp_config` in their link line.
- [ ] 1.3 Add `tests/config/SettingsTests.cpp` to `w2pp_tests` with one round-trip parse case; verify `ctest -R settings` discovers and passes it.

## 2. Settings model, validation and check mode

- [ ] 2.1 Declare the typed settings structs, the `config_version` value and one declarative key table containing every supported key with type, default, required flag and range/enum; verify a unit test asserts the table covers every documented key and no duplicate paths.
- [ ] 2.2 Implement parsing and strict validation (unknown keys, missing required sections, out-of-range values, unsupported version) returning the first diagnostic with key path, line/column and accepted range; verify tests cover one failure per category.
- [ ] 2.3 Implement the precedence order defaults → file → environment for the documented `W2PP_PG_*`, `W2PP_BCRYPT_COST`, `W2PP_AUTH_*` and `W2PP_REDIRECT_PASSWORD` overrides; verify tests prove each override wins and that secrets never appear in the returned diagnostic text.
- [ ] 2.4 Implement server-list parsing and validation, including group/peer count limits and loopback-as-local semantics, and expose the resolved table; verify tests cover a matching group, no matching group and an oversized list.
- [ ] 2.5 Add `--check-settings` to both executables, using the same load/validate path but no listener, database connection or file write; verify a valid document exits 0, an invalid one exits non-zero with the startup diagnostic, and no file is created or modified.
- [ ] 2.6 Add a documented sample `settings.toml` and a settings schema/precedence section to `docs/operations.md`; verify the sample passes `--check-settings` for both binaries.

## 3. DBSrv wiring

- [ ] 3.1 Replace the `Config.txt` storage load with the settings snapshot, keeping `storage::StorageConfig` as the struct consumed by `Database` and `AccountRepository`; verify the existing database test suite still passes.
- [ ] 3.2 Load `Sapphire` from `runtime.toml`, save it atomically on change, and remove `ReadConfig`/`WriteConfig` and the `CFileDB` write-back call; verify an admin Sapphire change survives a restart and `settings.toml` is byte-identical afterwards.
- [ ] 3.3 Move the redirect target and client identity to the settings section, take the redirect password from `W2PP_REDIRECT_PASSWORD`, and verify `dbsrv_db_paths.ps1` connects when set and fails startup with a clear diagnostic when redirect is enabled without it.
- [ ] 3.4 Update the DBSrv runtime-tree and configuration tables in `docs/operations.md`; verify the documented commands run as written against a migrated tree.

## 4. TMSrv wiring

- [ ] 4.1 Replace the `gameconfig.txt` reader, writer and generated defaults with the `[tmsrv.game]` section, preserving every legacy range and default; verify tests cover the defaults, a non-default value and an invalid treasure entry.
- [ ] 4.2 Replace `localip.txt` and `biserver.txt` with the settings section, including the optional-billing behavior; verify `tmsrv_smoke.ps1` passes with a settings document and a missing `local_ip` fails with a diagnostic.
- [ ] 4.3 Load and save the admin-tunable gameplay values in `runtime.toml` with a temp-file-and-rename write; verify an admin change survives a restart, an interrupted write keeps the previous file, and `settings.toml` is unchanged.
- [ ] 4.4 Populate the shared server list from the settings table and remove the `serverlist.txt` read while preserving `g_pServerList` and group/index derivation; verify the smoke test connects to the configured group and an unmatched local address fails startup.
- [ ] 4.5 Keep `readgameconfig` and `status` semantics on the new source; verify the console command reloads an edited settings document and the status output reflects the new values.

## 5. Migration tool

- [ ] 5.1 Implement `settings-migrate` to read a legacy runtime tree, write `settings.toml` and `runtime.toml`, report `mapped`/`defaulted`/`rejected` per key, refuse to overwrite existing files, and fail on any rejected value or an unset redirect password; verify each behavior with a unit test.
- [ ] 5.2 Add a golden test that migrates the legacy fixture tree, loads the result and asserts the effective settings match the legacy reader semantics, including the Sapphire and game-rule values.
- [ ] 5.3 Document the migration and rollback runbook, including the untouched legacy tree and the redirect password requirement; verify the runbook against the fixture tree end to end.

## 6. Importer configuration

- [ ] 6.1 Make `dbimport` read PostgreSQL settings from `--settings` or the environment instead of `--source/Config.txt`; verify the importer integration tests pass with a settings document.
- [ ] 6.2 Keep `--legacy-export` writing a legacy `Config.txt` with `Sapphire` and `LastCapsule` for rollback; verify the export test still asserts that file exists and loads with the previous binary layout.
- [ ] 6.3 Update the cutover runbook so the importer is invoked with the settings source and the rollback path is explicit; verify the documented commands against the fixture tree.

## 7. Integration, cleanup and verification

- [ ] 7.1 Update `tmsrv_smoke.ps1`, `dbsrv_loopback.ps1`, `dbsrv_db_paths.ps1`, `dbsrv_db_smoke.ps1` and `posix_smoke.sh` to generate `settings.toml` and assert `--check-settings`; verify every registered CTest passes or skips as designed.
- [ ] 7.2 Remove the now-unused legacy settings readers and writers, and grep the tree for `Config.txt`/`gameconfig.txt`/`localip.txt`/`serverlist.txt`/`biserver.txt`/`redirect.txt` to confirm only importer/export fixtures and documentation reference them; verify the build and unit tests.
- [ ] 7.3 Run the full verification pass: both preset builds, unit tests, database integration tests, smoke tests, the migration golden test and `--check-settings` on the sample document; verify there are no failures or unexpected skips.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the updated `docs/operations.md` agree.
