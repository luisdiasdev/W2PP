# Proposal

## Why

The shipped runtime tree still mirrors the decompiled Win32 layout:
`<root>/TMSRV/run/tmsrv` and `<root>/DBSRV/run/dbsrv`, each directory holding its
own copy of `settings.toml`, its own `runtime.toml`, its own `Log/` tree and a
content root reached through `../../Common`. Both servers already read *one*
settings schema from *one* document, so the split is pure path convention: it
duplicates the operator document an operator has to keep in sync, splits state
the settings loader already models as a single file, and forces a second
description of the layout (the opt-in `W2PP_RELEASE_ROOT` post-build copy) that
can and does drift from the install rules. Now that only the x64 targets remain
and no released runtime layout exists in the field, one Unix-shaped tree is
cheapest to adopt now and expensive to adopt later.

## What Changes

- The runtime tree becomes `<root>/bin`, `<root>/data`, `<root>/logs`,
  `<root>/settings.toml` and one runtime-overrides file per server at
  `<root>/dbsrv.runtime.toml` / `<root>/tmsrv.runtime.toml`. **BREAKING** for
  `<root>/TMSRV/run` + `<root>/DBSRV/run` and for `../../Common`.
- The process resolves its root as `--root <dir>`, then `W2PP_ROOT`, then the
  parent of the executable's directory, and changes its working directory to
  that root. **BREAKING** for the "working directory is the executable's
  directory" contract. Servers gain no `--settings` flag: the document is always
  `<root>/settings.toml`, so a check pass validates what a boot would read.
- The content pack root defaults to `<root>/data` and the manifest to
  `manifest.toml` directly below it; the packs stop living under a `content/`
  level inside a shared `Common` directory. **BREAKING** for
  `content.root = "../../Common"`.
- Logging moves into the process: `logs/<instance>-<sink>-YYYYMMDD[.N].log` with
  sinks `server`, `day`, `chat` and `item`, append semantics per day, rollover on
  date change and on a size cap, and retention enforced in-process from new
  `[logs] keep_days` / `[logs] max_file_mb` settings. **BREAKING** for the
  existing dated file names under `Log/`, `DayLog/`, `chat_log/` and
  `item_log/`.
- The external retention machinery is removed: `environments/linux/scripts/
  log-retention.sh`, `w2pp-logretention.service`, `w2pp-logretention.timer`,
  their install rules and `W2PP_LOG_RETENTION_DAYS`. Logs are deleted when they
  age out, not compressed.
- `W2PP_RELEASE_ROOT` and `cmake/copy_to_release.cmake` are removed; no preset
  writes outside its build tree, and install/CPack is the only way to produce a
  tree. **BREAKING** for the documented post-build copy.
- Install rules, the systemd units and `install.sh` place the servers under
  `<root>/bin`, create `<root>/data` and `<root>/logs`, run the units with the
  root as working directory, and grant write access only to `logs/` and the two
  runtime-overrides files.
- The operator CLIs learn the same root: `dbimport` accepts `--root` and defaults
  to `<root>/settings.toml`, and `settings-migrate` writes `settings.toml` plus
  both runtime-overrides files.

Out of scope: a second TMSrv instance inside one root (the layout keeps an
instance token in the file-name builder, but `--instance` and per-instance
settings overlays stay future work; one runtime root per instance is the
documented shape), a Windows CPack archive, and any change to log line formats,
the wire format, record layouts or the PostgreSQL schema.

## Capabilities

### New Capabilities

None. The change alters behavior owned by four existing capabilities.

### Modified Capabilities

- `build/cmake-vcpkg`: removes the opt-in legacy release tree copy and replaces
  the install-layout requirement with the `bin`/`data`/`logs` payload.
- `config/server-settings`: settings and content paths resolve against the
  runtime root, runtime overrides split per process, migration emits both files,
  and a new `[logs]` section carries the retention policy.
- `host/headless-runtime`: adds runtime root resolution and precedence, and
  replaces the "log files keep their names and rotation behavior" contract with
  the root-relative `logs/` sink model and in-process rotation.
- `deploy/linux-service`: install layout, operator-owned state, unit working
  directory, log retention ownership and per-instance shape follow the new tree.

## Impact

- `CMakeLists.txt` (release-copy cache variable and function, install
  destinations, harness arguments, log-retention install), `cmake/
  copy_to_release.cmake` (deleted).
- `Code/platform/Path.{h,cpp}` (root resolution), `Code/config/Settings.{h,cpp}`
  (`content` defaults, `[logs]` key table and serialization),
  `Code/config/RuntimeSettings.*`, `Code/config/LegacyMigration.cpp`,
  `Code/tools/{dbimport,settings_migrate}.cpp`.
- `Code/TMSrv/App.cpp`, `Code/TMSrv/Server.cpp`, `Code/DBSrv/App.cpp`,
  `Code/DBSrv/Server.cpp`, `Code/DBSrv/CFileDB.cpp`, plus a new shared log sink
  in `Code/host/`.
- `environments/linux/{install.sh,systemd/*}`, `environments/linux/scripts/
  log-retention.sh` (deleted).
- `tests/config`, `tests/content`, `tests/host` (new sink and root-resolution
  coverage), the seven CTest harness invocations and the seven PowerShell/bash
  integration scripts.
- `docs/operations.md`, `docs/deployment-linux.md`, `docs/platform-
  abstractions.md`, `README.md`, `AGENTS.md`, `.vscode/launch.json` and
  `.vscode/tasks.json`.
- No changes to record layouts, `Code/AbiGuards.h`, the wire protocol or
  `StorageConfig::kSchemaContract`.
