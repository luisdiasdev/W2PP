# Tasks

## 1. Runtime root resolution

- [x] 1.1 Add root resolution to `Code/platform/Path.{h,cpp}`: a function returning the resolved root (`--root` value, else `W2PP_ROOT`, else the parent of `ExecutableDirectory()`) and one that changes the working directory to it, returning an error string instead of a bare `bool`; verify with new cases in `tests/platform/PlatformTests.cpp` that a temporary tree resolves through each source and that precedence is option over environment.
- [x] 1.2 Replace the `SetWorkingDirectoryToExecutable()` call in `Code/TMSrv/App.cpp` and `Code/DBSrv/App.cpp` with the new resolution, accepting `--root <dir>` on the normal start path and on `--check-settings`/`--check-content`, and make an unusable root a fatal boot diagnostic with a non-zero exit; verify `tmsrv --root <scratch> --check-settings` reads `<scratch>/settings.toml` and a missing root exits non-zero naming the path.
- [x] 1.3 Add coverage in `tests/host/RuntimeTests.cpp` for the option/environment/derived precedence, an unusable root, and check mode reading the same document a boot would; verify the new cases pass under `ctest --preset windows-x64-debug -R "runtime|settings"`.
- [x] 1.4 Update `docs/platform-abstractions.md` and the "Runtime tree"/"Starting" sections of `docs/operations.md` to describe root resolution and `cwd == <root>`; verify no remaining mention of the executable-directory working directory in either file.

## 2. Settings schema and content defaults

- [x] 2.1 Change the `content.root` default to `data` and `content.manifest` to `manifest.toml` in `Code/config/Settings.{h,cpp}`, update the key-table help text for `content.root`, and update `settings.sample.toml`; verify `tests/content/ContentTests.cpp` asserts the new defaults and a document with no `[content]` section resolves `<root>/data/manifest.toml`.
- [x] 2.2 Add the `[logs]` section to the settings model and key table with `keep_days` (default 14) and `max_file_mb` (default 64) plus their accepted ranges and serialization; verify `tests/config/SettingsTests.cpp` covers the defaults, both range rejections, an unknown key inside `[logs]`, and that `settings.sample.toml` round-trips through the loader.
- [x] 2.3 Document `[logs]` in the settings key table of `docs/operations.md` and in `settings.sample.toml` comments; verify every documented key exists in the key table by loading the sample under `--check-settings`.

## 3. Per-process runtime overrides and operator CLIs

- [ ] 3.1 Add the per-process overrides file names to `Code/config/RuntimeSettings.*` and switch every call site (`Code/DBSrv/App.cpp`, `Code/DBSrv/CFileDB.cpp`, `Code/TMSrv/Server.cpp`) to `dbsrv.runtime.toml` / `tmsrv.runtime.toml`; verify a test that runs both save paths against one temporary root produces two files and leaves the settings document byte-identical.
- [ ] 3.2 Make `settings-migrate` write `settings.toml`, `dbsrv.runtime.toml` and `tmsrv.runtime.toml` into the output root (`Code/config/LegacyMigration.cpp`, `Code/tools/settings_migrate.cpp`) and update `tests/config/MigrationTests.cpp` to assert all three files load with the legacy effective values.
- [ ] 3.3 Add `--root <dir>` to `dbimport` (`Code/tools/dbimport.cpp`), defaulting the settings document to `<root>/settings.toml` while an explicit `--settings` still wins; verify the integration path `dbsrv_db_paths.ps1` imports with `--root` and that omitting both fails with a diagnostic naming the expected path.
- [ ] 3.4 Update the migration and rollback procedures in `docs/operations.md` (`settings-migrate`, `dbimport`, runtime overrides) to the new file names; verify the documented commands run as written against a scratch tree.

## 4. In-process logging, rotation and retention

- [ ] 4.1 Add a shared log sink to `Code/host/` (in `w2pp_core`) that opens `<root>/logs/<instance>-<sink>-YYYYMMDD.log`, appends within a day, rolls on date change and at `max_file_mb` into `.N` continuation files, creates the directory when missing, and deletes closed files older than `keep_days` matched by the date in the file name; verify `tests/host/LogSinkTests.cpp` covers naming, append after restart, date rollover, size rollover, retention deletion and directory creation using the injected clock.
- [ ] 4.2 Replace the six writers with the sink: `Log`, chat log and item log in `Code/TMSrv/Server.cpp`, and `Log`, `DayLog_ExpLog`, `DayLog_ItemLog` in `Code/DBSrv/Server.cpp`, keeping each line's existing format; verify a scratch-root run of both servers writes one file per sink under `<root>/logs` and `docs/operations.md`'s documented entry formats still appear.
- [ ] 4.3 Delete `environments/linux/scripts/log-retention.sh`, `w2pp-logretention.service`, `w2pp-logretention.timer`, their install rules in `CMakeLists.txt`, the `W2PP_LOG_RETENTION_DAYS` references and the rotation assertions in `tests/integration/release_payload_smoke.sh`; verify `grep -r "log-retention\|W2PP_LOG_RETENTION_DAYS"` returns nothing outside `openspec/changes/archive` and `docs/reports`.
- [ ] 4.4 Rewrite the log sections of `docs/operations.md` and `docs/deployment-linux.md` around the new file names, the `[logs]` keys and the absence of an external rotation job; verify the documented retention file-naming pattern matches what the sink writes in the test from 4.1.

## 5. Install rules, CMake and dev tree

- [ ] 5.1 Delete the `W2PP_RELEASE_ROOT` cache variable, `w2pp_copy_to_release()` and its two calls from `CMakeLists.txt`, and delete `cmake/copy_to_release.cmake`; verify a clean configure with `-DW2PP_RELEASE_ROOT=<tmp>` warns that the variable is unused and the build writes nothing outside its build tree.
- [ ] 5.2 Change the install destinations so the servers and CLIs land in `<prefix>/bin` and the sample settings, version file, service definitions and installer keep their existing relative places; verify `cmake --install <build> --prefix <tmp>` produces `<tmp>/bin/{tmsrv,dbsrv,content-pack,dbimport,settings-migrate}` and nothing under `TMSRV/` or `DBSRV/`.
- [ ] 5.3 Change the seven `add_test` invocations in `CMakeLists.txt` to pass `-Root <build>/<preset>/testroot` and have the harness scripts create `settings.toml`, the two overrides files, `data/` and `logs/` there; verify `ctest --preset windows-x64-debug -R "dbsrv|tmsrv|guild"` still runs the suites and each one logs under its scratch root.
- [ ] 5.4 Update `README.md` and `AGENTS.md` to describe `cmake --install --prefix` as the only way to produce a tree, remove the `W2PP_RELEASE_ROOT` instructions, and note that Linux Release still produces the CPack archive; verify no `W2PP_RELEASE_ROOT` reference remains in either file.

## 6. Linux deployment assets

- [ ] 6.1 Rewrite `environments/linux/systemd/{dbsrv.service,tmsrv@.service}` for the new layout: `WorkingDirectory=@W2PP_ROOT@`, `ExecStart@=@W2PP_ROOT@/bin/<server>`, and `ReadWritePaths` naming `<root>/logs` plus the process's own runtime overrides file only; verify `systemd-analyze verify` accepts the rendered units and a scratch-root run of the rendered `ExecStart` writes its log and overrides file.
- [ ] 6.2 Rewrite `environments/linux/install.sh` to copy `bin/*` into `<root>/bin` keeping the `.prev` rollback copies, install `share/` and `systemd/`, create `<root>/data` and `<root>/logs`, and never create `settings.toml` or an overrides file; verify `install.sh --dry-run` on a scratch root lists exactly those operations and a real run leaves an existing `settings.toml` untouched.
- [ ] 6.3 Update `docs/deployment-linux.md` (archive contents, install, upgrade, rollback, retention, second instance) for the new paths and one-root-per-instance shape; verify each documented path exists in the payload produced by 5.2 and 6.2.

## 7. Integration harness and editor tooling

- [ ] 7.1 Rework `tests/integration/posix_smoke.sh` to build `<root>/{bin,data,logs}`, place the packs directly under `<root>/data`, run `--root`-driven checks, and drop the fixtures it still writes that nothing reads (`BaseMob/`, `AttributeMap.dat`, `heightmap.dat`, `NPCGener.txt`); verify the script passes under the PostgreSQL test environment.
- [ ] 7.2 Rework `tests/integration/release_payload_smoke.sh` and `release_container_smoke.sh` for `<root>/bin/*`, `<root>/logs/*.log` assertions and the removed retention step; verify both pass against an archive built from 5.2.
- [ ] 7.3 Convert the five PowerShell suites (`dbsrv_db_paths`, `dbsrv_db_smoke`, `dbsrv_loopback`, `dbsrv_operator_sql`, `tmsrv_smoke`, `guild_state_restart`) from `-ExeDir`/`-CommonDir` to `-Root`, including their settings, overrides and log paths; verify each script runs to completion against a scratch root on the Windows host.
- [ ] 7.4 Update `.vscode/launch.json` and `.vscode/tasks.json` to launch `<root>/bin/*.exe` with the root as working directory, and update the README section that describes them; verify every configured program path resolves after 5.2 installs a payload.

## 8. Integration verification

- [ ] 8.1 Run the Windows x64 Debug and Release suites (`ctest --preset windows-x64-debug` and `windows-x64-release`, `-LE integration` first, then the full set) and confirm `platform-dependency-check`, `legacy-surface-check` and `release-payload-smoke` pass.
- [ ] 8.2 Run the Linux x86_64 Debug and Release suites in the WSL2 clone, including the `db` label, and confirm the packaged binary closure check still passes with the new `bin/` layout.
- [ ] 8.3 Confirm `Code/AbiGuards.h`, the wire protocol and `StorageConfig::kSchemaContract` are untouched and that `openspec validate --specs` passes with the change applied.

## Workflow follow-up

- Archive the change once the review requirements are satisfied and the archive prompt is run.
- Verify the archived specs describe the `bin`/`data`/`logs` layout and no longer mention `W2PP_RELEASE_ROOT` or the external retention job.
