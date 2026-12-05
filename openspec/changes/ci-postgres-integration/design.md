# Design

## Context

`.github/workflows/ci.yml` has four matrix jobs (Windows/Linux × Debug/Release). Each configures with `-DW2PP_RELEASE_ROOT=`, builds and runs:

```bash
ctest --preset <preset> -LE integration --output-on-failure
```

CMake registers `db-integration` with `LABELS "integration;db"` when `docker` is found (`CMakeLists.txt:761-783`). On Linux the test invokes `tests/db/run_db_tests.sh`, which starts `tests/db/docker-compose.yml`, exports `W2PP_TEST_DSN`, runs `w2pp_db_tests` and removes the stack. On Windows the DB path tests remain PowerShell/Compose-local.

## Goals / Non-Goals

**Goals:**

- Run the existing PostgreSQL suite on every CI event.
- Reuse the existing Compose runner; no new service definition or secret.
- Keep the four-job build matrix unchanged.
- Fail clearly when Docker is unavailable.

**Non-Goals:**

- Running DB tests on Windows CI.
- Replacing the Compose runner with a GitHub service container.
- Coverage thresholds or test-report dashboards.
- Changing PostgreSQL 19 or the test schema.

## Decisions

### D1. Add one matrix flag and one step

Add `db: true` to the Linux i386 Debug matrix entry. The workflow keeps four jobs; only the flagged job gets:

```yaml
- name: Test (PostgreSQL integration)
  if: matrix.db
  timeout-minutes: 20
  run: ctest --preset ${{ matrix.preset }} -L db --output-on-failure
```

`-L db` selects `db-integration` today and any future DB-labelled tests. The existing non-integration step remains unconditional, so the normal suite still runs everywhere.

### D2. Use the existing Compose runner

`db-integration` already owns the container lifecycle:
- per-run Compose project (`w2pp-dbtest-$$`);
- default host port `55432`, overridable with `W2PP_DB_PORT`;
- `postgres:19.0`, tmpfs data, healthcheck;
- `trap cleanup EXIT` removes containers/volumes.

No GitHub `services:` block is needed. The Ubuntu runner has Docker and the Compose plugin; the step checks both before running.

### D3. Preflight and diagnostics

Before the test:

```bash
docker info >/dev/null
docker compose version
```

A missing daemon/plugin fails with a clear message. On failure, upload `build/<preset>/Testing/Temporary/LastTest.log` (and the CTest output) as an artifact so a DB failure can be inspected without re-running.

### D4. Documentation

Update the CI table/section in `README.md` (and the operations command list if useful) to say the Linux Debug job also runs `ctest -L db`, and give the local command:

```bash
ctest --preset linux-x86-debug -L db --output-on-failure
```

Mention Docker as the prerequisite and that the suite uses a throwaway database.

## Risks / Trade-offs

- **Docker availability.** GitHub-hosted Ubuntu images provide Docker; a self-hosted or restricted runner may not. The preflight makes the failure explicit.
- **Image pull time.** The first run pulls `postgres:19.0`; the step timeout should cover the pull plus tests. If the image is unavailable, the job fails rather than skipping.
- **32-bit client to 64-bit server.** The Linux i386 build links the x86 libpq and connects to the x64 PostgreSQL container over TCP; this is the same path used locally.
- **Fixed port.** Port `55432` may be busy; the runner supports `W2PP_DB_PORT`, but CI does not need to override it.
- **Workflow time.** The DB step adds several minutes to one job; it is isolated from the other three.

## Migration Plan

1. Add the matrix flag and preflight/DB steps.
2. Add the failure-log artifact upload.
3. Update README/operations docs.
4. Open a PR and confirm the Linux Debug job runs and passes the DB step; confirm the other jobs are unchanged.
5. Rollback is removing the step; the CMake test and local runner remain.

## Impact

- `.github/workflows/ci.yml`, `README.md`, optionally `docs/operations.md`.
- No code or schema changes.
