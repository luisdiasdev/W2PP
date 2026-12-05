# Proposal

## Why

DBSrv still gates the admin port with `Admin.txt`: `Code/DBSrv/Server.cpp` re-reads the file on every admin accept and fills `pAdminIP[MAX_ADMIN]`. The list is deployment configuration, not game content, and the file is the last standalone security input after TMSrv's `Admin.txt`/`Mac.txt` removal.

Moving it to `settings.toml` gives DBSrv the same validated, typed, single-document configuration as the other deployment values and removes a plaintext file that must be kept next to the executable.

## What Changes

- Add `[dbsrv] admin_ips = ["1.2.3.4", ...]`, at most `MAX_ADMIN` entries.
- Validate every entry as an IPv4 address at settings load; reject malformed/out-of-range addresses and duplicate entries with a diagnostic.
- Apply the list into `pAdminIP` at boot before the admin listener accepts connections.
- Remove `ReadAdmin`, the `Admin.txt` open, and the per-accept file read.
- Add a DBSrv `reloadsecurity` command that re-reads `settings.toml`, validates it and swaps the allowlist atomically; on failure the previous list stays active.
- Update the sample settings, operations docs and the loopback/db-path integration tests.

Out of scope: changing the admin protocol, the admin account challenge, or TMSrv security settings.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config/server-settings`: adds the DBSrv admin allowlist and its reload behavior.

## Impact

- Changed: `Code/config/Settings.{h,cpp}`, `Code/DBSrv/{App,Server}.{h,cpp}`, `settings.sample.toml`, `docs/operations.md`, integration tests.
- Operators move the existing `Admin.txt` entries into `settings.toml`; the file is no longer read.
- No database or content-pack changes.
