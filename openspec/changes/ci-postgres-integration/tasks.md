# Tasks

## 1. Workflow

- [x] 1.1 Add `db: true` to the `linux-x86-debug` matrix entry; leave the other three entries unchanged.
- [x] 1.2 Add a Docker/Compose preflight step for flagged jobs: `docker info` and `docker compose version`, with an actionable failure message.
- [x] 1.3 Add the PostgreSQL test step after the non-integration test step: `ctest --preset linux-x86-debug -L db --output-on-failure`, with a 20-minute step timeout.
- [x] 1.4 Confirm the configure step leaves `W2PP_DB_TESTS` at its default ON and that `db-integration` is registered when Docker is present.
- [x] 1.5 Upload the CTest log/output on failure for the flagged job.

## 2. Documentation

- [x] 2.1 Update the CI section of `README.md`: the Linux Debug job also runs `ctest -L db`; the other jobs still exclude integration tests.
- [x] 2.2 Document the local reproduction command and the Docker/Compose prerequisite.
- [x] 2.3 Update `docs/operations.md` if its CI/test instructions repeat the old “integration is never in CI” statement.

## 3. Verification

- [x] 3.1 Run the local Linux Debug configure/build and `ctest -L db`; verify the Compose stack starts, the DB suite passes and the containers/volumes are removed.
- [x] 3.2 Run the normal non-integration suite on Linux Debug; verify it still passes and remains independent of Docker.
- [ ] 3.3 Open a PR and verify the Linux Debug job runs the DB step, the other three jobs are unchanged and all jobs pass.
- [ ] 3.4 Verify a deliberately failing DB test fails the job and uploads the log.
- [x] 3.5 Confirm no repository secrets or service containers are required.

## Workflow follow-up

- Archive after CI is green.
- Future DB tests only need the `db` label to join the gate.
