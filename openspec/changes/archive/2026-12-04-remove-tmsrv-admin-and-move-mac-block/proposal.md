# Proposal

## Why

Two TMSrv security paths are leftovers from the Windows deployment and are actively harmful:

- `CReadFiles::ReadAdmin` loads `../../DBSRV/Run/Admin.txt` into `pAdminIP`, but the only consumer is the `npko` command. `npko` is limited to three hard-coded account names (`VERBANSKI`, `MATEUS654`, `PTR0X`), rewrites DBSrv's `Admin.txt` from the TMSrv process, and grants the caller's IP a DBSrv admin slot. DBSrv already re-reads its own `Admin.txt` on every admin accept, so the TMSrv copy has no legitimate use.
- `CReadFiles::ReadMacblock` reads `../../DBSRV/Run/Mac.txt` into `pMac[200]`. The timer condition is inverted (`if (SecCounter % 120) ReadMacblock();`), so the file is opened and parsed about twice per second instead of once per two minutes, and the file has no writer in the repository. The MAC block list is operator configuration and belongs in `settings.toml` with the other validated settings.

This change removes the cross-process admin flow and moves the MAC block list to validated settings, leaving DBSrv's own admin allowlist untouched.

## What Changes

- Remove the `npko` command from `Code/TMSrv/imple.cpp`.
- Remove `CReadFiles::ReadAdmin`, `ADMIN_PATH`, `pAdminIP` and the `ReadAdmin` declaration from TMSrv.
- Remove `CReadFiles::ReadMacblock`, `MAC_BLOCK_PATH` and the second-tick call.
- Add `[tmsrv.security]` to `settings.toml`:
  ```toml
  [[tmsrv.security.mac_block]]
  address = [0, 0, 0, 0]
  ```
  Each entry has exactly four decimal octets in `0..255`, and at most 200 entries are accepted.
- Apply the list into `pMac` at boot; the existing login check keeps using `pMac`.
- Add a `reloadsecurity` console command that re-reads and validates `settings.toml`, swaps the MAC list atomically, and keeps the previous list when the new document is invalid.
- **BREAKING**: `Mac.txt` is no longer read by TMSrv; `npko` no longer exists, and TMSrv no longer writes DBSrv's `Admin.txt`.

Out of scope: DBSrv's `Admin.txt` allowlist, the guild world-state change, and any database-backed MAC or admin storage.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `config/server-settings`: adds TMSrv security settings, removes the TMSrv admin-file flow and defines the reload behavior.

## Impact

- Changed: `Code/config/{Settings.h,Settings.cpp}`, `Code/TMSrv/{CReadFiles.h,CReadFiles.cpp,App.cpp,imple.cpp,ProcessSecMinTimer.cpp,Server.h,Server.cpp}`, `settings.sample.toml`, `docs/operations.md`.
- Tests: settings loader tests for MAC entries, a TMSrv login-block test, and the existing configuration/smoke suites.
- Operator impact: move any `DBSRV/Run/Mac.txt` entries into `settings.toml`; delete or archive `Admin.txt` from the TMSrv tree; no restart-free `npko` grant remains.
- No database or content-pack changes.
