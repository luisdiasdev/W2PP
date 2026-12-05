# AGENTS.md

Operating guide for coding agents in the W2PP repository. Read this before the
first edit. For behavior details, follow the links into `docs/` and `openspec/`;
this file only records the constraints that are expensive to rediscover.

## What this repository is

W2PP is a headless C++20 reconstruction of a W2 game/DB server pair, built from
a decompiled server release. It contains:

- **TMSrv** — the game server: sessions, world/mob/item state, message handlers.
- **DBSrv** — the database server: accounts, characters, guild state, ranking.
- **Shared libraries** — asio networking, host lifecycle, platform wrappers,
  validated settings, content packs, PostgreSQL storage and credential hashing.

Both servers are console applications. They open no window, require no desktop,
change their working directory to the executable's directory and are controlled
through console commands or `Ctrl+C`/`SIGINT`/`SIGTERM`.

Supported host targets are **Windows x86 (Win32)**, **Windows x64**,
**Linux i386 (32-bit)** and **Linux x86_64**, in Debug and Release. The legacy
on-disk and on-wire layouts depend on the Win32 x86 ABI; the Linux i386 build
intentionally reproduces it, and every target pins the record layout with
fixed-width fields (see invariants).

## Non-negotiable invariants

1. **Frozen x86 record ABI on every supported target.** The 12-byte header,
   816/536/1352/7808/840-byte records and their field offsets are pinned by
   `Code/AbiGuards.h`. Layout-sensitive fields must use fixed-width integer
   types, never bare `long`, pointer-sized types or `long double`. Windows
   x86/x64 and Linux x86_64 use their native alignment; the Linux i386 build
   adds `-malign-double` and `_TIME_BITS=64` / `_FILE_OFFSET_BITS=64` to match
   Win32 x86. Do not remove those flags or add ARM/ARM64 presets.
2. **Frozen wire format.** The frame header is 12 bytes and the
   keyword/transform/checksum scheme is fixed by the closed-source client. See
   `Code/net/Protocol.h`, `docs/net-protocol.md` and `Code/AbiGuards.h`.
3. **Frozen record layouts.** `HEADER` is 12 bytes; account/character records
   are 7808/816/536 bytes, capsule 1352, selected-character 840. Sizes **and**
   selected field offsets are pinned by `Code/AbiGuards.h`. Any layout-sensitive
   change must keep the guards passing on all supported targets; use fixed-width
   integer types, never bare `long` or pointer-sized types, in persisted/wire
   structures.
4. **Platform seam.** Project sources outside `Code/platform/` must not include
   Win32 headers or call Win32/MSVC-only CRT functions. Use the wrappers in
   `Code/platform/` (files, paths, clock, diagnostics). The
   `platform-dependency-check` CTest enforces this.
5. **Standalone asio.** Do not introduce Boost.
6. **toml++ is header-only here.** Link the `w2pp_toml` interface target
   (`TOML_HEADER_ONLY=1`); **never** link `tomlplusplus::tomlplusplus`. The
   vcpkg static library uses the plain i386 ABI and mixing it with
   `-malign-double` makes parsed integers read as zero.
7. **Content packs and `settings.toml` are the source of truth.** Do not
   resurrect the removed legacy loaders, legacy settings files, NPC export state
   or production debug dumps. `legacy-surface-check` guards this.
8. **Storage never throws.** The storage layer returns `bool`/`Result` with an
   error string. All SQL uses bound parameters; identifiers are compile-time
   constants. PostgreSQL errors are values, not exceptions. TOML parse
   exceptions are caught at the loader boundary only.
9. **Both servers stay headless and portable.** Fatal boot errors log and exit
   non-zero; warnings log and continue. No dialogs, windows or interactive
   prompts.

## Build and test

Requirements: CMake >= 3.25, vcpkg with `VCPKG_ROOT` set, and a toolchain for
the target (Visual Studio 2022 Win32 or x64 on Windows; native GCC/Ninja for
Linux x86_64 or multilib GCC/Ninja for Linux i386). Always use the presets;
they select the correct architecture, triplet and build directory.

```powershell
# Windows (x86-debug/x86-release or x64-debug/x64-release)
$env:VCPKG_ROOT = "C:\dev\vcpkg"
cmake --preset x86-debug
cmake --build --preset x86-debug
ctest --preset x86-debug --output-on-failure
```

```bash
# Linux (linux-x86-debug/linux-x86-release or linux-x64-debug/linux-x64-release)
export VCPKG_ROOT="$HOME/.vcpkg"   # this host's vcpkg clone (see WSL2 note below)
cmake --preset linux-x86-debug
cmake --build --preset linux-x86-debug
ctest --preset linux-x86-debug --output-on-failure
```

- Also verify the matching Release preset (`x86-release`, `x64-release`,
  `linux-x86-release`, `linux-x64-release`) when changing build files,
  ABI-sensitive code or shared behavior.
- Binaries land in `build/x86-<config>/<Config>/` and
  `build/x64-<config>/<Config>/` (`.exe` on Windows) and in
  `build/linux-x86-<config>/` or `build/linux-x64-<config>/`.
- On Windows x86 a post-build step copies the servers (and Debug PDBs) into
  `../release/TMSRV/run` and `../release/DBSRV/run`. Disable with
  `-DW2PP_RELEASE_ROOT=`. Windows x64 and Linux copies are opt-in, so an x64
  build never overwrites the x86 release tree.
- Reproduce CI with `-DW2PP_RELEASE_ROOT=` at configure time and
  `ctest --preset <preset> -LE integration --output-on-failure`.

Test selection:

```text
ctest --preset <preset> -R <regex>          # one test/case
ctest --preset <preset> -LE integration     # fast unit/static suite
ctest --preset <preset> -L db              # PostgreSQL integration (Docker)
```

Labels are `static`, `integration` and `db`. Integration tests need fixed ports
and process timing; `db-integration` also needs Docker with Compose v2 and uses
host port `55432` by default. Without Docker, configure with
`-DW2PP_DB_TESTS=OFF`; the DB binary exits with CTest's skip code `77` when no
DSN is provided. Do not assume the full `ctest` suite is CI-safe.

### Validating Linux targets through WSL2

A WSL2 distro `Ubuntu-24.04` is available on the Windows host, so Linux i386
(and, once it lands, Linux x86_64) builds can be validated locally instead of
waiting for CI. Use the clone that already lives **inside** the WSL filesystem:

```text
distro : Ubuntu-24.04 (WSL2)
repo   : /home/luisdias/dev/github/luisdiasdev/w2pp   (remote: origin = the fork)
vcpkg  : /home/luisdias/.vcpkg   -> export VCPKG_ROOT="$HOME/.vcpkg"
```

Never build the Windows checkout across the boundary
(`/mnt/e/wyd/test-setup/w2pp`): 9p I/O makes CMake/vcpkg/Ninja crawl and path
case/permission mismatches produce confusing failures. Keep the Windows checkout
authoritative and move code through git only:

```powershell
# Windows side: publish the branch under validation
git push -u origin <branch>
```

```bash
# WSL side: wsl -d Ubuntu-24.04, then
export VCPKG_ROOT="$HOME/.vcpkg"
cd ~/dev/github/luisdiasdev/w2pp
git fetch origin
git checkout <branch>        # or `git pull --ff-only` if already on it
cmake --preset linux-x86-debug
cmake --build --preset linux-x86-debug
ctest --preset linux-x86-debug -LE integration --output-on-failure
```

Or as a single non-interactive call from Windows (single quotes so PowerShell
leaves `$HOME` to bash):

```powershell
wsl -d Ubuntu-24.04 -- bash -lc 'export VCPKG_ROOT="$HOME/.vcpkg" && cd ~/dev/github/luisdiasdev/w2pp && git fetch origin && git checkout <branch> && cmake --preset linux-x86-debug && cmake --build --preset linux-x86-debug && ctest --preset linux-x86-debug -LE integration --output-on-failure && cmake --preset linux-x64-debug && cmake --build --preset linux-x64-debug && ctest --preset linux-x64-debug -LE integration --output-on-failure'
```

- The distro already has the CI prerequisites: CMake 3.28, Ninja, GCC 13 with a
  working `-m32` (meaning `gcc-multilib g++-multilib libc6-dev-i386`). If it is
  ever recreated, install them with the same package list the Linux CI jobs use
  in `.github/workflows/ci.yml`.
- The `linux-x86-*` presets (i386, `x86-linux` + community overlay) remain the
  local gate for the 32-bit target, and `linux-x64-*` (`x64-linux`, native
  compiler) is the local gate for Linux x86_64 work. Run both when a change
  touches the build files, `Code/AbiGuards.h`, record codecs or any
  pointer-width-sensitive code.
- Docker Compose is reachable from WSL (Rancher Desktop), so `ctest --preset
  linux-x86-debug -L db` and `ctest --preset linux-x64-debug -L db` work there
  too; both use the same host port `55432` as on Windows, so do not run them at
  the same time. Without Docker, configure with `-DW2PP_DB_TESTS=OFF`.
- Reproduce the Linux CI job exactly: configure with `-DW2PP_RELEASE_ROOT=` so no
  release tree is touched, and keep `-LE integration` for the fast loop.
- Servers read commands from a terminal only; under WSL use
  `W2PP_FORCE_CONSOLE=1` when piping input (`settings.sample.toml` copied to
  `settings.toml` next to the binary as usual).
- Do not create commits in the WSL clone that you then have to hand-carry back —
  treat it as a throwaway validation mirror and re-sync from `origin`. A dirty
  tree there will also block `git checkout <branch>`.
- WSL is an addition, never a replacement: the Windows x86 (and x64) presets
  still have to pass on the host before a change is done.

## Run locally

Copy `settings.sample.toml` next to the executable as `settings.toml`, then
validate it with `tmsrv --check-settings` / `dbsrv --check-settings`. Start
DBSrv before TMSrv; if both DB connect attempts fail during boot, TMSrv exits.

Ports are fixed: TMSrv `8281`; DBSrv `7514` (game-server link) and `8895` (NP
admin); the billing link is optional. Console commands are read only from a
terminal, so set `W2PP_FORCE_CONSOLE=1` when feeding commands through a pipe in
scripts. See `docs/operations.md` for runtime trees and the full command list.

## Architecture map

| Path | Responsibility |
| --- | --- |
| `Code/TMSrv/` | Game server. Handlers are `_MSG_*.cpp`; dispatch in `ProcessClientMessage.cpp` / `ProcessDBMessage.cpp`; outbound helpers in `SendFunc.cpp`; world state in `CUser`, `CMob`, `CItem`, event modules. |
| `Code/DBSrv/` | DB server. Account/character file compatibility, ranking and guild state. |
| `Code/net/` | asio transport: acceptor/connector/session, framing, billing link, retry ladder, local address. |
| `Code/host/` | Headless runtime: `io_context`, lifecycle, console, signal-driven shutdown. |
| `Code/platform/` | The only sanctioned OS seam: files, filesystem, paths, clock, diagnostics. |
| `Code/config/` | `settings.toml` model, strict validation, environment precedence, legacy migration. |
| `Code/content/` | Versioned content packs: manifest, typed pack codecs, validation, conversion, client artifacts. |
| `Code/storage/` | libpq wrapper, migrations, repositories, record codecs, legacy importer. |
| `Code/security/` | Credential bytes and BCrypt password/token hashing. |
| `Code/tools/` | CLIs: `content-pack`, `dbimport`, `settings-migrate`. |
| `Code/Basedef.h` | Legacy globals and record definitions shared by both servers. Treat as compatibility surface. |
| `tests/` | Catch2 unit tests by area, PowerShell/bash integration scripts, PostgreSQL tests. |
| `docs/` | Operator, protocol, storage and platform references. |
| `openspec/` | Capability specs and change artifacts (source of truth for behavior). |
| `third_party/bcrypt/` | Vendored BCrypt implementation. |

Target dependency direction: `tmsrv`/`dbsrv` → `w2pp_core` → `w2pp_config` /
`w2pp_content`; `dbsrv` also → `w2pp_storage` → `w2pp_bcrypt`. Prefer extending
the typed `config` / `content` / `storage` layers over growing the legacy globals
and `Basedef` structures. The decompiled TMSrv/DBSrv code is intentionally kept
close to the original; do not refactor it just for style.

## Coding conventions

- **Formatting:** tabs for indentation, Allman braces (opening brace on its own
  line), four-space continuation alignment. Keep line lengths similar to the
  surrounding file.
- **Modern code:** lowercase namespaces, PascalCase types/functions, `k`-prefixed
  constants, trailing `_` on private data members when the class already follows
  that convention. Use `std::` containers and fixed-width `<cstdint>` types.
- **Legacy code:** preserve the decompiled style, names, comments and (where
  present) BOM/legacy encoding. Do not reformat or mass-transcode legacy files;
  make surgical changes and keep the diff reviewable.
- **Errors:** return `bool` or `Result` with an error/diagnostic string; report
  through `platform::ReportWarning` / `ReportError` / `ReportFatal`. No exceptions
  in server/storage paths.
- **Headers:** modern headers use `W2PP_<AREA>_<NAME>_H` guards; older/legacy
  headers use `_NAME_` guards. Preserve the local style.
- **Includes:** project headers first, then standard headers. From `Code`, include
  by subsystem path (`"config/Settings.h"`); from a sibling subsystem use a
  relative path (`"../net/Protocol.h"`). Tests include under `Code` root and
  Catch2 first.
- **Comments:** explain *why* and legacy behavior, matching the existing
  documentation-heavy style. Update the relevant `docs/*.md` when a contract
  changes.
- **Adding settings:** update the key table/validation in `Code/config/`,
  `settings.sample.toml`, `docs/operations.md` and
  `tests/config/SettingsTests.cpp` together. Unknown keys and out-of-range values
  must fail startup with an actionable diagnostic.
- **Changing the schema:** append a new numbered `MigrationStep` in
  `Code/storage/Schema.cpp`, bump `StorageConfig::kSchemaContract`, update
  `docs/storage-schema.md` and add coverage under `tests/db/`. Never edit an
  already-applied migration in place.

## Testing expectations

- Fixes and behavior changes need a regression test in the matching
  `tests/<area>/` directory. Test names are lowercase behavioral sentences
  (e.g. `TEST_CASE("applying a snapshot fills effects, guilds, items and rates")`).
- New unit tests go into `w2pp_tests`; new PostgreSQL tests go into
  `w2pp_db_tests` and `tests/db/`, not the unit binary.
- Run the focused test first, then `ctest --preset <preset> -LE integration`.
  Run the affected integration label when touching networking, startup,
  settings, content or storage.
- Build and test both 32-bit and 64-bit targets on the affected host when
  touching build files, `AbiGuards.h`, record codecs or pointer-width-sensitive
  code; the Windows x64 and Linux x86_64 presets are the x64 gates.
- Treat `platform-dependency-check` and `legacy-surface-check` as required
  tests. If they fail, fix the code rather than weakening the checker.
- Codec/layout work must replay the legacy fixtures (`tests/codec/`,
  `tests/fixtures/`) and keep `Code/AbiGuards.h` assertions intact.

## OpenSpec workflow

This repository uses OpenSpec with the default `spec-driven` schema:

- `openspec/specs/<capability-path>/spec.md` — current merged behavior.
- `openspec/changes/<change>/` — proposal, design, tasks and delta specs.
- `openspec/changes/archive/YYYY-MM-DD-<change>/` — completed changes.

Use the repository skills in `.agents/skills/openspec-*` (propose, apply,
update, sync, archive, explore) and let the CLI drive state:

```bash
openspec list --json
openspec status --change "<name>" --json
openspec instructions apply --change "<name>" --json
openspec validate --specs
openspec instructions archive --change "<name>" --json
```

Rules that matter:

- Proposing is planning-only. Do not edit project code until the user starts the
  apply workflow.
- Preserve an existing capability's full path when editing it. Spec deltas use
  `## ADDED Requirements`, `## MODIFIED Requirements` and
  `## REMOVED Requirements`; a MODIFIED block must carry the whole requirement
  and every surviving scenario.
- Update `tasks.md` checkboxes only at the exact tracked location, then re-run
  `openspec instructions apply` to confirm progress.
- Do not hand-create `openspec/` state, do not hand-edit completed archives, and
  preserve `.openspec.yaml` when archiving.
- Keep behavior docs (`docs/`) and capability specs consistent. If code and a
  spec disagree, stop and ask which is authoritative.

**Known repo state:** the active change is `openspec/changes/x64-port/`
(formerly `linux-x64-port`). It adds Windows x64 and Linux x86_64 to the
supported matrix while keeping Windows x86 and Linux i386. The implementation
lives on `feat/x64-port` (build gate, presets, fixed-width `LearnedSkill`,
pointer-width fixes, x64 harness runs, CI matrix and docs); treat its artifacts
as the source of truth until it is reviewed and archived.

## Definition of done for a change

1. Code builds in the affected Debug configuration; build-system or ABI changes
   also build Release on every target the change affects (Windows x86/x64,
   Linux i386/x86_64 for ABI or build changes). Windows x86/x64 run on the host;
   the Linux targets go through the WSL2 clone described above.
2. Focused tests pass, then the non-integration suite; affected integration/DB
   tests pass or are explicitly reported as skipped.
3. `Code/AbiGuards.h` still compiles on all four targets; wire/on-disk bytes and
   sizes are unchanged unless the change explicitly says otherwise.
4. No new Win32/MSVC usage outside `Code/platform/`; no Boost; toml++ stays
   header-only; no removed legacy surface returns.
5. `docs/` and the OpenSpec delta specs describe the new behavior, and
   `openspec validate --specs` passes.
6. The diff is scoped; decompiled legacy code is touched only where necessary.

## Tooling notes

- This repo is indexed by CodeGraph (`.codegraph/`). Prefer
  `codegraph explore "<symbol or question>"` (or the `codegraph_explore` MCP
  tool) over grep/read loops when locating code or tracing call paths.
- `.opencode/agents/` and `.opencode/commands/` provide architecture reports,
  ADRs, C4/Mermaid diagrams and dependency audits. Their output goes under
  `docs/reports/`; do not hand-edit generated reports.
- CI lives in `.github/workflows/ci.yml` and runs the eight-job matrix
  (Windows x86/x64 and Linux i386/x86_64, each Debug and Release) with
  `fail-fast: false`; the Linux i386 jobs install multilib and the Linux i386
  Debug job owns the PostgreSQL suite. Docs/OpenSpec-only changes
  intentionally skip the build matrix. Run the same configure/build/test
  commands locally before changing the workflow.
- Commit messages follow Conventional Commits with an area scope, e.g.
  `feat(storage): ...`, `fix(content): ...`, `docs(openspec): ...`,
  `ci: ...`, `chore: ...`.
- This project can be run either on Windows (PowerShell) or Linux (bash/zsh). So
  try to identify the shell first, before start issuing platform-specific commands.
