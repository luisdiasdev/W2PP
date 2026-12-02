# Design

## Context

See `proposal.md` for motivation and `specs/config/server-settings/spec.md` for the behavior contract.

Current code:

- `Code/TMSrv/CReadFiles.cpp:62` defines `ReadAdmin`, reading `../../DBSRV/Run/Admin.txt` into `pAdminIP`.
- `Code/TMSrv/imple.cpp:1436` implements `npko`; it calls `ReadAdmin`, rewrites DBSrv's `Admin.txt`, and only accepts three hard-coded account names.
- `Code/TMSrv/CReadFiles.cpp:100` defines `ReadMacblock`, reading `../../DBSRV/Run/Mac.txt` into `pMac[200]`.
- `Code/TMSrv/ProcessSecMinTimer.cpp:116` calls `ReadMacblock` with an inverted modulo, so it runs roughly twice per second.
- `Code/TMSrv/ProcessDBMessage.cpp:355` checks `pMac` after a successful account check.
- `Code/DBSrv/App.cpp:301` calls DBSrv's own `ReadAdmin` on every admin accept; that path is independent and stays.

The settings loader already supports typed array-of-tables entries (`server_list.groups`, `tmsrv.game.treasure`), so the MAC list can reuse the same validation and serializer machinery.

## Goals / Non-Goals

**Goals:**

- Remove the `npko` privilege path and TMSrv's admin-IP state.
- Move the MAC block list into validated `settings.toml`.
- Keep the login MAC check working without any file I/O on a timer.
- Add an explicit reload command with all-or-nothing behavior.

**Non-Goals:**

- Changing DBSrv's `Admin.txt` allowlist or its per-accept re-read.
- Moving MAC blocking into PostgreSQL or DBSrv.
- Adding accounts, IP-based bans or per-account hardware bans.
- Reloading gameplay settings through `reloadsecurity`.

## Decisions

### D1. Delete `npko`; do not replace it

`npko` is a privilege-granting operation on a different process, guarded by literal account names. The correct replacement is the existing DBSrv admin flow: an operator with access to DBSrv's `Admin.txt` or admin client manages the allowlist. TMSrv gets no equivalent command.

Remove the whole branch from `imple.cpp`, including the `ReadAdmin` call, the `fopen("../../DBSRV/Run/Admin.txt", "wt")` block, the hard-coded account comparisons, and the success message. Delete `pAdminIP` from `Server.cpp`/`Server.h` and `ReadAdmin`/`ADMIN_PATH` from `CReadFiles.*`.

This is a deliberate breaking change: any workflow that depended on `npko` must move to the DBSrv admin path.

### D2. Settings schema

Add to `config::TmsrvSettings`:

```cpp
struct MacBlockEntry
{
    std::array<std::int32_t, 4> address{};
};

struct SecuritySettings
{
    std::vector<MacBlockEntry> mac_block;
};
```

`TmsrvSettings` gains `SecuritySettings security;`.

`KeySpec` entries, following the `tmsrv.game.treasure` pattern:

```cpp
{ "tmsrv.security.mac_block", ValueKind::TableArray, false, "",
  0, 0, 0, 200, nullptr, "0-200 entries" },
{ "tmsrv.security.mac_block[].address", ValueKind::IntegerArray, true, "",
  0, 255, 4, 4, nullptr, "4 values in 0-255" },
```

`Populate` reads the array, `Serialize` writes it back, and the sample document shows one commented example. The loader already rejects unknown keys, wrong array lengths and out-of-range integers, so no new value kind is needed.

### D3. Apply at boot into the existing `pMac`

Keep `STRUCT_BLOCKMAC pMac[MAX_MAC]` and the login check unchanged. Add `ApplySecuritySettings(const config::SecuritySettings &)`:

1. `memset(pMac, 0, sizeof(pMac))`.
2. Fill entries in order; empty entries stay all-zero and the login loop already skips them.
3. Log the count, not the addresses.

Call it after `LoadServerSettings()` and before the listener starts, alongside `ApplyGameSettings`. The loader caps the list at `MAX_MAC` (200), so no truncation is needed at runtime.

### D4. `reloadsecurity` is atomic and security-only

Add a console command next to `readgameconfig`/`reloadmob`. It:

1. Loads `settings.toml` with `config::Load(..., ProcessKind::GameServer)` into a temporary `Settings`.
2. On failure, logs the diagnostic and leaves the current `pMac` untouched.
3. On success, calls `ApplySecuritySettings` with the new `mac_block` and copies only `tmsrv.security` into the live `g_settings`. Game values are not reapplied; `reloadsecurity` is not a replacement for `readgameconfig`/restart.

The command does not write any file. It is intentionally narrower than a full settings reload so an operator can update a blocklist without changing drop rates mid-session.

### D5. Remove the timer read

Delete `CReadFiles::ReadMacblock`, `MAC_BLOCK_PATH`, the `ReadMacblock` call in `ProcessSecMinTimer`, and the `CReadFiles.h` declarations. TMSrv no longer opens `Mac.txt` at runtime.

This also removes the inverted-modulo bug without changing the intended “reload periodically” behavior; reloads are now explicit and validated.

### D6. Documentation and operator migration

- Add `[[tmsrv.security.mac_block]]` to `settings.sample.toml` and `docs/operations.md`.
- Remove `Admin.txt` from the TMSrv runtime tree; DBSrv's tree keeps it.
- Remove `Mac.txt` from the TMSrv runtime inputs and document the conversion:
  ```text
  0 1.2.3.4
  ```
  becomes
  ```toml
  [[tmsrv.security.mac_block]]
  address = [1, 2, 3, 4]
  ```
- Document that `npko` is gone and that DBSrv's admin allowlist is managed through DBSrv.

## Risks / Trade-offs

- **`npko` removal is breaking.** Any operator script or habit that used it must switch to DBSrv's admin flow. The command was restricted to three literal account names, so the loss is small and the security improvement is large.
- **MAC list is now static until reload.** The old path re-read a file continuously (even if at the wrong cadence). `reloadsecurity` restores explicit updates without per-tick file I/O.
- **Settings document grows with the blocklist.** 200 entries is bounded and the loader reports the accepted range.
- **Reload scope.** `reloadsecurity` deliberately does not apply gameplay changes; an operator who edits both sections needs a restart or the existing game-config reload path. This avoids surprising mid-session rule changes.
- **DBSrv admin flow remains file-based.** That is existing behavior and outside this change; a future change can move DBSrv's allowlist to settings or the database.

## Migration Plan

1. Add the settings fields, key specs, population, serialization and sample entry.
2. Apply the list at boot and add `reloadsecurity`.
3. Remove `npko`, `ReadAdmin`, `pAdminIP` and the MAC file loader/call.
4. Convert the operator's `Mac.txt` entries into `settings.toml`; remove the TMSrv `Admin.txt` from the runtime tree.
5. Run `--check-settings`, then start TMSrv and verify a listed MAC is rejected and a non-listed one proceeds.
6. Rollback is the previous binary plus the old `Mac.txt`/`Admin.txt` files; the new binary ignores those files.

## Impact

- `Code/config/Settings.h`, `Settings.cpp` (model, key specs, populate, serialize).
- `Code/TMSrv/CReadFiles.h/.cpp`, `App.cpp`, `imple.cpp`, `ProcessSecMinTimer.cpp`, `Server.h/.cpp`.
- `settings.sample.toml`, `docs/operations.md`.
- Tests under `tests/config/` and a TMSrv login/smoke test.
