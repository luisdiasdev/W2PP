# Design

## Context

See `proposal.md` — Why. Constraints that shape the approach:

- The runtime tree is executable-relative and fixed: `platform::SetWorkingDirectoryToExecutable()`
  resolves the real path via `/proc/self/exe` (`Code/platform/Path.cpp`), so the
  process always works in the directory the binary actually lives in. The
  content root is `../../Common` from there.
- Operator files already live in that working directory (`settings.toml`,
  `runtime.toml`, `Log/`, `DayLog/`, `chat_log/`, `item_log/`), and
  `runtime.toml` is written with temp-file-and-rename, so symlinking it into a
  versioned payload would replace the symlink with a regular file.
- `main()` in both servers already parses `--check-settings` and
  `--check-content` before touching configuration, which gives a natural place
  for an additive `--version` flag.
- DBSrv needs PostgreSQL 19, a matching schema contract and a completed import;
  the password only reaches it through `W2PP_PG_PASSWORD` / `PGPASSWORD` / a
  libpq password file.
- CI currently must not publish anything (`build/ci-validation`), and the four
  matrix jobs run with read-only permissions; the `gh` CLI is not available on
  any supported host and must not be introduced.
- There is no `install()` rule, no CPack configuration and no `project(... VERSION ...)`
  today, so neither a package nor a version query exists.

## Goals / Non-Goals

**Goals:**

- One command in a Linux Release build produces one versioned, relocatable
  archive; one documented procedure turns it into two supervised services.
- An upgrade replaces binaries only; nothing operator-owned is rewritten.
- Version identification without starting a server.
- Keep the existing opt-in `W2PP_RELEASE_ROOT` copy and every preset behavior
  intact.

**Non-Goals:**

- Container images and orchestration (the tarball is the layer they will wrap
  later).
- Provisioning PostgreSQL, content packs or the database import.
- Multiple TMSrv instances beyond what the unit template already allows.
- The NP admin tool and its `8895` listener.
- Automatic deployment from CI.

## Decisions

### Package with CMake `install()` + CPack `TGZ`

`install()` rules describe the payload once; CPack's `TGZ` generator turns them
into the archive, and a developer can still run `cmake --install --prefix <dir>`
from the same rules.

- Alternative — hand-written `tar` script: duplicates the file list and drifts
  from the targets.
- Alternative — `deb`/`rpm`: needs `fpm`/lintian-style tooling in CI and a
  distribution/version matrix we do not want to own yet.
- Alternative — container image only: rejected here (kept as the follow-up
  shape).

Archive layout (top-level directory from CPack):

```
w2pp-<version>-linux-x64/
  TMSRV/run/tmsrv
  DBSRV/run/dbsrv
  bin/content-pack, dbimport, settings-migrate
  share/settings.sample.toml
  share/w2pp-version.txt
  systemd/dbsrv.service, tmsrv@.service, w2pp-logretention.service,
          w2pp-logretention.timer, dbsrv.env.example
  bin/log-retention.sh
  install.sh
```

`TMSRV/run` and `DBSRV/run` mirror the existing `W2PP_RELEASE_ROOT` layout, so
the unpacked directory is itself a valid runtime root once `Common/` and the
operator files are added (this keeps one layout contract instead of two).

No test executable, probe, object file or build path is installed; the package
step is a separate target, so a plain build still writes only to the build tree.

### One version source, exposed as `--version`

`project(w2pp VERSION <major>.<minor>.<patch>)` feeds a generated
`Version.h` (`configure_file`), used by:

- `--version` in both servers and the CLIs (printed before configuration is
  read, next to the existing check-mode flags — a surgical insertion in each
  `main()`),
- the archive name (`CPACK_PACKAGE_FILE_NAME`) and `share/w2pp-version.txt`.

Alternatives rejected: a hand-maintained constant (drifts from the tag) and
`git describe` at build time (the tag is not available in an archive build and
would make the version depend on the checkout).

Version bumps and tags are manual: the release workflow only reacts to
`v<major>.<minor>.<patch>` tags and fails when the tag and `project(VERSION)`
disagree.

### Deploy into a persistent runtime tree; stage payloads by version

Because the working directory *is* the binary's directory, the deployed binary
must sit in the run directory that also holds the operator files. Layout:

```
/opt/w2pp/
  TMSRV/run/{tmsrv, settings.toml, runtime.toml, Log/, DayLog/, ...}
  DBSRV/run/{dbsrv, settings.toml, runtime.toml, Log/, DayLog/, ...}
  Common/content/...
  .staged/<version>/            # unpacked archive, kept for rollback
  .staged/<version>/...         # previous versions pruned by the operator
```

`/srv/w2pp` vs `/opt/w2pp` is an operator choice baked into the unit files as a
single `W2PP_ROOT` variable in the deployment script; the documented default is
`/opt/w2pp`.

Upgrade = stop TMSrv, stop DBSrv, copy `tmsrv`/`dbsrv`/CLIs/units from the new
staged payload over the runtime tree (keeping `tmsrv.prev`/`dbsrv.prev`), start
DBSrv, start TMSrv, verify. Rollback = copy `.prev` back and restart the same
way. `settings.toml`, `runtime.toml`, logs, content and the database are never
touched by the copy, which is exactly the invariant the spec pins.

Rejected alternative — versioned payload directory with a `current` symlink and
operator files symlinked in: `runtime.toml`'s temp-file-and-rename would break
the symlink, and log writes would land inside an otherwise immutable payload.

### systemd units: one DBSrv, one templated TMSrv

- `dbsrv.service` — a plain unit; `After=network-online.target`, `Wants=network-online.target`.
- `tmsrv@.service` — a template; the instance name is the instance label
  (`tmsrv@0-0` for group 0 slot 0) and selects the per-instance environment file
  (`/etc/w2pp/tmsrv-%i.env`). The default deployment enables exactly one
  instance, whose run directory is `<root>/TMSRV/run`. A second instance needs
  its own runtime root (so `<root>/Common` still resolves) plus a drop-in that
  overrides `WorkingDirectory`, `ExecStartPre`, `ExecStart` and
  `ReadWritePaths`; no payload change is involved.
- Both: `User=w2pp`, `Group=w2pp`, `WorkingDirectory=<root>/<SRV>/run`,
  `ExecStart=<root>/<SRV>/run/<binary>`, `KillSignal=SIGTERM`,
  `Restart=on-failure`, `RestartSec=5`, and hardening that keeps the content
  root read-only (`NoNewPrivileges=yes`, `PrivateTmp=yes`,
  `ProtectSystem=strict`, `ProtectHome=yes`, `ReadWritePaths=<run dir>`).
- `TimeoutStopSec=120` because graceful shutdown retries pending guild writes
  and the daily logs before exiting.
- `ExecStartPre=<binary> --check-settings` and `--check-content` so a bad
  document or pack fails the unit instead of binding a listener; `Restart=on-failure`
  plus a fast `RestartSec` would otherwise hot-loop on a permanent misconfiguration,
  so the units also set `StartLimitIntervalSec`/`StartLimitBurst`.
- Ordering: `tmsrv@.service` gets `After=dbsrv.service` and `Wants=dbsrv.service`
  (ordering without cascade-restarting the game server when DBSrv is restarted).
- No `W2PP_FORCE_CONSOLE` in the units: stdin is `/dev/null`, so the console
  reader stays off. Reload commands (`reloadmob`, `readguildname`, …) remain
  available through the documented FIFO procedure with `W2PP_FORCE_CONSOLE=1`,
  which is an operator action, not the default service mode.

### Secrets: `EnvironmentFile` for the database password

`/etc/w2pp/dbsrv.env` (`0600 root:w2pp`) with `W2PP_PG_PASSWORD=...`, referenced
by `EnvironmentFile=` in `dbsrv.service`; `dbsrv.env.example` ships in the
archive without a value. Alternatives: `LoadCredential=` (systemd ≥ 247) would
require a wrapper to translate the credential file into the environment variable
DBSrv reads; a libpq `PGPASSFILE` is supported as an equal alternative and is
documented.

### Retention timer instead of logrotate

The servers append to dated files under `Log/`, `DayLog/`, `chat_log/` and
`item_log/` and hold the active handle open, with no reopen command. The file
names already encode the date, and the servers open a new file when the date
changes, so `logrotate` is the wrong tool: a glob matches files that are already
closed (rotating them renames history) and `copytruncate` truncates every
matched file, including ones that must keep their content.

The deployment therefore ships `bin/log-retention.sh` plus a daily
`w2pp-logretention.timer`: closed files older than one day are compressed and
anything older than `W2PP_LOG_RETENTION_DAYS` (14 by default) is deleted. The
active file is never touched, so no line can be lost, and a single timer covers
both servers and all four directories.

- Alternative — `logrotate` with `copytruncate`: zeroes historical files that
  match the glob.
- Alternative — `logrotate` without `copytruncate`: leaves the running process
  writing into a renamed file and creates an empty replacement per day.

### Publishing: one tag-gated job, pre-release suffixes allowed

Validation workflows stay read-only and artifact-free. A separate self-contained
job runs only for `v<version>` tags, repeats configure/build/test/package, checks
the tag against the generated version, gates the dependency closure and publishes
through the REST API with the job token. A tag suffix (`v1.0.0-rc1`) compares
against the same project version and is published as a GitHub pre-release, which
is what makes a throwaway end-to-end validation possible without claiming a
stable version.

- Alternative — publish from the validation matrix: the matrix is skipped for
  documentation-only changes and must stay read-only, so a tag could silently
  publish nothing.
- Alternative — a pinned third-party release action: more supply-chain surface
  than the few REST calls needed, and re-runs already replace assets by name.

### No external runtime library; the closure is gated in CI

The vcpkg `x64-linux` triplet resolves `libpq` (and its OpenSSL dependency) as
static archives, so the packaged servers need only the C++ runtime and libc:
`readelf -d` on a Release build reports `libstdc++.so.6`, `libm.so.6`,
`libgcc_s.so.1` and `libc.so.6`, and no `RPATH`/`RUNPATH`. The archive therefore
ships no shared library and the deployment documentation names no database
client package.

The release job gates on exactly that: an allowlist for the `NEEDED` entries and
a rejection of any `RPATH`/`RUNPATH`. A future dependency that switches to a
shared library fails the job instead of producing an archive that cannot start
on a clean host.

- Alternative — bundle vcpkg's libraries with an `$ORIGIN` RPATH: unnecessary
  today and would make crypto/zstd patching our responsibility.
- Alternative — document a system `libpq5` prerequisite (the original plan):
  wrong after checking the actual link line, which uses `libpq.a`.

## Risks / Trade-offs

- [A dependency starts linking shared] → the release job's `NEEDED` allowlist
  and the clean-container smoke run fail before an unusable archive is
  published.
- [`copytruncate` loses lines written during rotation] → daily rotation,
  compression and 14-file retention keep the window small; the alternative is
  a server-side reopen hook that does not exist.
- [Staged payload accumulates on the host] → the procedure prunes all but the
  current and previous version; disk use is two payloads (a few MB each).
- [A bad settings/content change fails the unit and `Restart=on-failure` loops]
  → `StartLimitBurst`/`StartLimitIntervalSec` stop the loop and the preflight
  diagnostic lands in the journal and the dated log.
- [`ProtectSystem=strict` hides a legacy write path under `../../Common`] →
  the hardening is validated by the existing POSIX smoke test plus a manual
  boot of both units against a real content root before the runbook is
  documented; if such a write exists, its directory is added to
  `ReadWritePaths` and called out in the runbook rather than weakening the
  sandbox globally.
- [Tag and `project(VERSION)` disagree] → the release job fails before
  publishing anything.
- [Publishing needs `contents: write`] → granted only to the tag-gated job;
  fork pull requests keep read-only and the validation matrix is untouched.
- [Unit files bake `<root>` at install time] → the units are templates rendered
  by the documented install step from a single `W2PP_ROOT` setting, so a
  non-default root does not require editing several files by hand.

## Migration Plan

1. Release: tag `v<version>` → CI builds, tests, packages and publishes the
   archive plus checksum.
2. Install: create the service account, unpack the archive into
   `.staged/<version>`, run the install step (copies binaries into
   `TMSRV/run`/`DBSRV/run`, renders and installs the units and logrotate
   drop-in), place `settings.toml` (from `settings.sample.toml`) with the
   host's LAN address in `[server_list]` and `tmsrv.local_ip`, place `Common/`,
   migrate content with `content-pack`, run `dbimport`, write
   `/etc/w2pp/dbsrv.env`, run both check modes, then enable and start DBSrv
   before TMSrv.
3. Upgrade/rollback: stop TMSrv, stop DBSrv, copy the new binaries (or the
   `.prev` pair) over the runtime tree, start DBSrv, start TMSrv, verify with
   `--version` and the listener check. No database or content step is part of a
   binary-only upgrade; a schema-affecting release refuses to start on a
   mismatched contract, which is the rollback signal.

## Open Questions

- Release-note policy (auto-generated notes vs. a maintained `CHANGELOG`) can be
  settled when the first tag is cut; it does not change the workflow shape.
- Whether the eventual container image reuses this tarball as its `COPY` source
  or rebuilds in a builder stage — deferred to the container change.
