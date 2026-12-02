# Tasks

## 1. Remove the TMSrv admin flow

- [ ] 1.1 Delete the `npko` branch from `Code/TMSrv/imple.cpp`, including the `ReadAdmin` call, the `Admin.txt` write, the hard-coded account checks and the success reply; verify the command is treated as unknown and no file is written.
- [ ] 1.2 Remove `CReadFiles::ReadAdmin` and `ADMIN_PATH` from `CReadFiles.h/.cpp`; verify no reference remains.
- [ ] 1.3 Remove `pAdminIP` from `Code/TMSrv/Server.h`/`Server.cpp` and confirm no TMSrv code reads it.
- [ ] 1.4 Verify TMSrv never opens `Admin.txt` at startup, during a session or at shutdown, and that DBSrv's admin accept path is unchanged.

## 2. Settings schema for MAC blocking

- [ ] 2.1 Add `MacBlockEntry`, `SecuritySettings` and `TmsrvSettings::security` to `Code/config/Settings.h`.
- [ ] 2.2 Add the `tmsrv.security.mac_block` and `tmsrv.security.mac_block[].address` key specs, population and serialization; verify `Save`/`Serialize` round-trip the list.
- [ ] 2.3 Add loader tests for a valid list, empty list, wrong octet count, value outside `0..255`, unknown key and more than 200 entries.
- [ ] 2.4 Verify `--check-settings` accepts a valid list and rejects each invalid case with the key, entry and accepted range.

## 3. Apply the MAC list at runtime

- [ ] 3.1 Add `ApplySecuritySettings` that clears `pMac` and fills it from `settings.tmsrv.security.mac_block`; verify the resulting array matches the configured entries.
- [ ] 3.2 Call it after `LoadServerSettings()` and before the listener starts; verify a blocked MAC is rejected at login and an unlisted MAC proceeds.
- [ ] 3.3 Remove `CReadFiles::ReadMacblock`, `MAC_BLOCK_PATH`, the `CReadFiles.h` declaration and the `ProcessSecMinTimer` call; verify TMSrv no longer opens `Mac.txt`.
- [ ] 3.4 Verify an empty list behaves like the old empty file: no MAC is blocked and logins are unaffected.

## 4. Reload command

- [ ] 4.1 Add `reloadsecurity` to the TMSrv console command list and help text.
- [ ] 4.2 Re-read and validate `settings.toml`, apply only the MAC list on success, and keep the previous list on failure with the diagnostic logged.
- [ ] 4.3 Verify a changed list takes effect without a restart and a bad document leaves the old list active.
- [ ] 4.4 Verify `reloadsecurity` does not change gameplay values and does not write any file.

## 5. Documentation and verification

- [ ] 5.1 Add `[[tmsrv.security.mac_block]]` to `settings.sample.toml` and document the `Mac.txt` conversion in `docs/operations.md`.
- [ ] 5.2 Remove `Admin.txt` and `Mac.txt` from the TMSrv runtime tree and note that DBSrv keeps its own `Admin.txt`.
- [ ] 5.3 Update the command documentation to remove `npko` and add `reloadsecurity`.
- [ ] 5.4 Run both preset builds, the config/unit tests, the smoke tests and a login test for a blocked and an allowed MAC; verify no failures or unexpected skips.

## Workflow follow-up

- Archive the change after review.
- Verify the archived `config/server-settings` spec and `docs/operations.md` agree.
- Keep the database-backed guild-state change separate.
