# Proposal

## Why

W2PP builds and runs on Linux x86_64, but there is no deployable unit: no
install or package target, no published artifact, no service definition and no
operator runbook for a Linux host. Today a deployment means building on the
target and hand-copying binaries into a runtime tree, which is not repeatable
and has no version to roll back to. Operators need to pull a versioned Release
tarball from GitHub and run both servers as supervised services on a VM.

## What Changes

- Add an install/package target to the CMake project so a Release build
  produces a versioned, relocatable Linux x86_64 tarball containing the two
  servers, the operator CLIs (`content-pack`, `dbimport`, `settings-migrate`),
  `settings.sample.toml`, the systemd unit templates and their logrotate
  drop-in.
- Publish that tarball (and a checksum) as a GitHub Release asset from CI on
  version tags, while pull-request and branch-build validation keeps running
  with read-only permissions and publishes nothing. **BREAKING** for the
  existing "no deployment or publishing" CI requirement.
- Add systemd service units for DBSrv and TMSrv that encode the runtime tree,
  the executable-directory working directory, the PostgreSQL password through
  the environment, the preflight check modes and the graceful `SIGTERM` path.
- Add logrotate handling for the in-tree `Log/`, `DayLog/`, `chat_log/` and
  `item_log/` files, which currently grow without bound.
- Document the deployment: install the tarball, place the runtime tree, migrate
  and place content, provision PostgreSQL, enable the units, verify, upgrade and
  roll back.

Out of scope: content pack generation and database import/provisioning (the
operator supplies both from a legacy tree out of band), container images,
Kubernetes, monitoring, the NP admin tool and its `8895` listener, and multiple
TMSrv instances in one group (the design keeps per-instance units possible but
the runbook and defaults cover a single game server).

## Capabilities

### New Capabilities

- `deploy/linux-service`: how the servers are installed and supervised on a
  Linux x86_64 host — service units, runtime tree placement, secret handling,
  preflight, restart and shutdown behavior, log rotation, and the operator
  upgrade/rollback procedure.

### Modified Capabilities

- `build/cmake-vcpkg`: adds a packaging requirement — install rules and a
  versioned Linux tarball with a fixed layout, built from the existing presets
  and never containing operator-owned data or secrets.
- `build/ci-validation`: replaces "CI never publishes" with tag-driven release
  publishing that leaves pull-request and branch validation read-only and
  artifact-free.

## Impact

- `CMakeLists.txt` (install rules, CPack configuration, version source) and
  possibly `cmake/` helper modules.
- `.github/workflows/ci.yml` plus a release workflow (or an additional job),
  and the repository permissions model for tag events.
- New `environments/linux/` tree: systemd unit templates and a logrotate
  drop-in.
- `docs/operations.md`, a new `docs/deployment-linux.md`, and `README.md`.
- Runtime dependency surface: the packaged binaries link the vcpkg `libpq`
  shared library, so the artifact must either bundle it or name the system
  package; the release job verifies the resolved dependencies.
- No changes to record layouts, wire format, settings schema or PostgreSQL
  schema.
