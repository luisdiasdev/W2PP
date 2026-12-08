# Design

## Context

See `proposal.md` - Why. Constraints that shape the approach:

- Every existing path in the codebase is relative and anchored on the process
  working directory, which `platform::SetWorkingDirectoryToExecutable()` sets to
  the executable's directory. Legacy code writes `sprintf("./Log/...")`,
  `./DayLog/...`, `./chat_log/...` and `./item_log/...`; the settings loader
  receives the literal `"settings.toml"`; `content::Load` resolves
  `content.root` (default `"../../Common"`) against that working directory.
- `config::Load` already reads one document for both processes
  (`ProcessKind::DbServer` / `GameServer`), and `RuntimeOverrides` already models
  one file with a DBSrv section and a TMSrv section, written atomically through
  `SaveRuntime*`.
- The `.ps1`/`.sh` integration harness runs the build-tree binaries and passes
  `-ExeDir` plus `-CommonDir .../../../Common`; `posix_smoke.sh` already builds
  its own throwaway tree and copies the binaries into it.
- Only Windows x64 and Linux x86_64 are supported, and the ABI, wire format and
  PostgreSQL schema are frozen and out of scope.

## Goals / Non-Goals

**Goals:**

- One runtime root hosting both servers with one `settings.toml`, one content
  root and one log directory.
- One path-resolution rule for the whole payload, expressed once and used by
  boot, check mode and the CLIs.
- Logging ownership inside the process, so the payload ships no rotation job.
- One layout description: the install rules, with no build-time copy path.

**Non-Goals:**

- Per-instance settings overlays or a `--instance` option.
- A Windows CPack archive.
- Changing log line formats, the captured sinks' content or the diagnostic
  messages operators grep for.
- Moving the local PostgreSQL, the content-pack generator or `settings-migrate`
  output semantics beyond the two renamed overrides files.

## Decisions

### Root resolution: option, then environment, then parent of the executable

The process resolves one runtime root and changes into it:
`--root <dir>` > `W2PP_ROOT` > `parent(executable directory)`. A single helper in
`Code/platform/Path` returns the root and a second changes the working directory,
so both servers and both check modes cannot diverge. The derived default is what
makes the installed layout self-describing (`<root>/bin/tmsrv` derives `<root>`),
and the option is what makes the same binary usable from a build tree, from a
test scratch root, or against a second root on one host.

Alternatives rejected: leaving cwd at the executable's directory (cannot express
`bin/` plus root-level `settings.toml`); requiring the operator to set the
working directory (systemd could, but a manual start then silently reads the
wrong root); compiling the install prefix in (breaks relocatable archives and
makes the payload non-copyable).

Consequence: all root-relative defaults are expressed **from the root**, not from
the executable — `content.root` defaults to `data`, not `../data`.

### Settings document: one fixed path, no override

The document is always `<root>/settings.toml`. No `--settings`, no upward search
order. A search order would let `--check-settings` validate a document the boot
would not read, and an override would make "which document is live" a runtime
question. A second deployment is a second root, which the root option already
expresses.

### Runtime overrides: one file per process

`dbsrv.runtime.toml` and `tmsrv.runtime.toml` at the root, each read and written
only by its own process through the existing atomic `SaveRuntime*` path. The
alternative — one shared `runtime.toml` with a prefix-merge — reintroduces a
read-modify-write race between two independent processes for a file whose only
purpose is to remember values each process alone changes.

### `data` is the content root

`<root>/data` holds the manifest and packs directly, so the defaults become
`content.root = "data"` and `content.manifest = "manifest.toml"`. Keeping the
`content/` level (`data/content/manifest.toml`) would preserve the current
defaults verbatim but leave a level whose only justification was the old
`Common/content` nesting. `content.root` stays a settings key so packs can still
live on another volume.

### Logging: one directory, instance and sink in the file name, rotation in-process

`<root>/logs/<instance>-<sink>-YYYYMMDD[.N].log`, with `instance` from the
executable stem (parameterised in the sink so a future `--instance` only changes
the token), `sink` in `server|day|chat|item`, and `.N` only for a size-cap
continuation. Writing appends within a day; rollover happens on a date change and
when `max_file_mb` is reached; retention deletes closed files older than
`keep_days`, matched by the date in the file name rather than mtime, so a restore
or copy cannot resurrect or prematurely delete history.

Rationale: the current scheme opens a new file per process start, which is why an
external job was needed at all — and that job could only compress and delete
files it never had open. Owning the handle makes rotation correct by
construction. Alternatives rejected: per-run files (`logs/dbsrv.log` plus `.1`,
`.2`) lose the day boundary operators reason about; a directory per server
recreates the split this change removes.

The sink creates `<root>/logs` when it is missing. The current behaviour — open a
file in a directory that does not exist and discard every line — is a silent data
loss bug that a helper owning the handle can simply fix.

No compression: gzip would add a dependency to a payload that currently links
only libpq/OpenSSL statically. Accepted trade-off, recorded in the proposal.

### Retention settings under `[logs]`

`[logs] keep_days` and `[logs] max_file_mb` are validated by the existing
declarative key table, so unknown keys and out-of-range values already fail
startup with the documented diagnostic. The environment variable
`W2PP_LOG_RETENTION_DAYS` is dropped rather than kept as a second precedence
level for one non-secret value.

### One runtime root per TMSrv instance

Multiple game servers stay possible by running each instance against its own root
(`--root`), not by sharing one root. Sharing is blocked by more than file names:
`[tmsrv] local_ip` selects the server group by matching local addresses, so two
TMSrvs in one root would select the same group. The instance token in the log
builder keeps a future `--instance` additive.

### Install rules are the only producer of a tree

`W2PP_RELEASE_ROOT`, the post-build copy function and
`cmake/copy_to_release.cmake` are deleted, so nothing writes outside the build
tree on a default configure. A developer who wants a tree runs `cmake --install
<build-dir> --prefix <root>`, or points the binary at a scratch root with
`--root`. Alternatives rejected: a `stage` custom target (a second layout
description that drifts from the install rules — the exact problem being
removed); a Windows CPack archive (out of scope, no operator consumes it).

### Harness passes `--root` instead of using the build-tree location

The seven CTest invocations build a scratch root
(`<build>/<preset>/testroot/{settings.toml,*.runtime.toml,data,logs}`) and pass
it to the build-tree binaries. Copying binaries into a staged `bin/` on every test
would re-verify CMake's install rules in tests that are not about them; deriving
the root from the build-tree location would make `build/<preset>` a runtime root
with `CMakeCache.txt` as its neighbour. The payload smoke test remains the place
that proves the installed shape end to end.

### CLIs: `dbimport` gains a root option, `settings-migrate` keeps `--output`

`dbimport` operates **on** a tree, so it accepts `--root` and defaults to
`<root>/settings.toml`. `settings-migrate` **produces** a tree into an arbitrary
output directory that may not exist yet and may not be the running root, so
`--output` stays and it writes `settings.toml`, `dbsrv.runtime.toml` and
`tmsrv.runtime.toml` below it.

## Risks / Trade-offs

- [Check mode and boot resolve the root differently] → one helper in
  `Code/platform/Path` used by both entry points, with a test that an explicit
  `--root` in check mode reads the same path a boot would.
- [systemd `ProtectSystem=strict` makes the root unwritable, so a missed
  `ReadWritePaths` entry fails at the first log line or overrides write] → the
  units name the log directory and the process's overrides file explicitly, and
  the payload smoke test starts both servers from an installed root and asserts
  the log files appear.
- [Fixed `content.root` default changes a shipped contract] → the sample
  document, the settings tests and the spec delta state `data`; a missing pack
  root still fails loudly with the resolved path.
- [Log file names change, so existing parsers and the deleted retention script
  stop matching] → documented in the migration plan; the sink tokens keep the
  four streams distinguishable, and the line format inside each file is
  unchanged.
- [Losing gzip means a long outage can always delete old history] → retention is
  a bound, not an archive; the deployment doc states that operators who need
  history must ship logs off-host.
- [Developers lose the convenience copy into a tree] → `cmake --install
  --prefix` and `--root` cover both workflows; `README.md` and `AGENTS.md` show
  the command.
- [Two roots on one host double the content tree] → content is read-only and can
  be a shared mount through the still-configurable `content.root`.

## Migration Plan

There is no fielded release of this layout, so the migration is a one-way
in-place move of operator state, not a compatibility layer.

1. Stop both units.
2. Create `<root>/bin`, `<root>/data`, `<root>/logs`.
3. Move the binaries and CLIs to `<root>/bin` and the packs from
   `<root>/Common/content` to `<root>/data` (manifest and pack files directly
   below it).
4. Move one `settings.toml` to `<root>/settings.toml`; if two divergent copies
   exist, reconcile them before starting (the two sections belong in one
   document).
5. Replace the old `runtime.toml` with `dbsrv.runtime.toml` (sapphire section) and
   `tmsrv.runtime.toml` (game section), or delete it and let the servers rewrite
   the values on the next console change.
6. Delete `Log/`, `DayLog/`, `chat_log/`, `item_log/`, `bin/log-retention.sh`, the
   `w2pp-logretention` units and `W2PP_LOG_RETENTION_DAYS`; set `[logs]` in the
   settings document.
7. Install the new payload and restart DBSrv, then TMSrv.

Rollback is the inverse: restore the previous payload with its own tree and the
saved `runtime.toml`/log directories. The database schema contract is unchanged,
so no data migration is involved in either direction.

## Open Questions

None. The deferrable items (`--instance` and per-instance settings overlays) are
recorded as non-goals and do not change the specs, the approach or the task
breakdown.
