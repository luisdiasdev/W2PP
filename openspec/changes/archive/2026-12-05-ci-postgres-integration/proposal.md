# Proposal

## Why

PostgreSQL is now the authoritative store for accounts, characters, cargo, capsules and guild world state. The storage/integration tests that exercise schema migrations, repositories, grants and guild state are still excluded from CI:

```text
ctest --preset <preset> -LE integration
```

`db-integration` is registered by CMake when Docker is available, but every CI job filters it out. A schema or repository regression can therefore merge with only unit-test coverage.

The project already has a hermetic Compose runner (`tests/db/run_db_tests.sh`) that starts PostgreSQL 19 on a per-run project/port, waits for health and removes the stack afterwards. CI can use it directly.

## What Changes

- Add a `db: true` flag to the Linux i386 Debug matrix entry and a PostgreSQL integration step after the normal test step.
- Run `ctest --preset linux-x86-debug -L db --output-on-failure` (currently selects `db-integration`; future DB tests inherit the label).
- Preflight `docker info` and `docker compose version` so a missing container runtime fails with an actionable message.
- Upload the CTest log on failure.
- Keep the existing non-integration gate for every matrix job; the DB step is additive and does not change the four-job build matrix.
- Document the new CI coverage and the local reproduction command.

Out of scope: Windows-hosted PostgreSQL tests, GitHub service containers (the existing Compose runner owns the lifecycle), coverage reporting, and changing the PostgreSQL version.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `build/ci-validation`: adds a PostgreSQL integration gate on the Linux Debug job.

## Impact

- Changed: `.github/workflows/ci.yml`, `README.md`, optionally `docs/operations.md`.
- CI time: one additional PostgreSQL Compose startup and the `w2pp_db_tests` suite on the Linux Debug job.
- No production code, database schema or content changes.
