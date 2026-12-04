# Tasks

## 1. Settings model and validation

- [ ] 1.1 Add `DbSettings::admin_ips` to `Code/config/Settings.h`.
- [ ] 1.2 Add the `dbsrv.admin_ips` `StringArray` key spec with the `MAX_ADMIN` limit, population and serialization.
- [ ] 1.3 Add `ValidateAdminIps`: parse each entry with `ParseIPv4`, reject malformed/out-of-range addresses and duplicates with the list index and accepted format.
- [ ] 1.4 Add loader tests for a valid list, empty list, malformed address, out-of-range octet, duplicate and over-limit list.

## 2. DBSrv runtime

- [ ] 2.1 Add `ApplyAdminSettings` that clears `pAdminIP` and fills it from `dbsrv.admin_ips`.
- [ ] 2.2 Call it at boot before the admin listener starts.
- [ ] 2.3 Remove `ReadAdmin`, the `Admin.txt` literal and the call in `AcceptAdminConnection`.
- [ ] 2.4 Verify a listed address reaches the challenge and an unlisted address is logged and closed.
- [ ] 2.5 Verify an empty list accepts no admin address, matching a missing `Admin.txt`.

## 3. Reload

- [ ] 3.1 Add `reloadsecurity` to the DBSrv console dispatch and help text.
- [ ] 3.2 Re-read and validate `settings.toml`; apply only the admin list on success and keep the old list on failure.
- [ ] 3.3 Verify a changed list takes effect without restart and an invalid document leaves the old list active.

## 4. Documentation and integration

- [ ] 4.1 Add `[dbsrv] admin_ips` to `settings.sample.toml`.
- [ ] 4.2 Update `docs/operations.md`: remove `Admin.txt` from the DBSrv runtime tree, document the conversion and `reloadsecurity`.
- [ ] 4.3 Update `tests/integration/dbsrv_loopback.ps1` and `tests/integration/dbsrv_db_paths.ps1` to write the allowlist in settings instead of `Admin.txt`.
- [ ] 4.4 Run both preset builds, config tests, DB integration tests and the loopback admin accept test.
- [ ] 4.5 Verify DBSrv never opens `Admin.txt` at startup, during an accept or at shutdown.

## Workflow follow-up

- Archive after review.
- The file-drop bridge change can then assume no `Admin.txt` to migrate.
