# Design

## Context

`Code/DBSrv/Server.cpp` defines `ReadAdmin`, which opens `Admin.txt` relative to the DBSrv executable, parses `index a.b.c.d` lines and fills `pAdminIP[MAX_ADMIN]`. `AcceptAdminConnection` calls it before every accept. The file is the only source of the admin address allowlist.

The settings loader already has a strict schema, `ParseIPv4`/`IPv4ToString` helpers and the `reloadsecurity` pattern used by TMSrv.

## Goals / Non-Goals

**Goals:**

- One validated source for DBSrv's admin allowlist.
- No `Admin.txt` read at runtime.
- Reload without restarting DBSrv.
- Keep the existing admin ID/password challenge unchanged.

**Non-Goals:**

- Moving admin identity or passwords into settings.
- Replacing the admin tool protocol.
- Changing `MAX_ADMIN` or the admin port.

## Decisions

### D1. `dbsrv.admin_ips` as a string array

`DbSettings` gains:

```cpp
std::vector<std::string> admin_ips;
```

The key is a `StringArray`, optional, at most `MAX_ADMIN` (10) entries. After population, a dedicated `ValidateAdminIps` loop parses each entry with `ParseIPv4`, rejects invalid values, and rejects duplicates after normalization. Using strings keeps the document operator-friendly:

```toml
[dbsrv]
admin_ips = ["127.0.0.1", "10.0.0.5"]
```

An empty/absent list is valid and accepts no admin address, matching a missing `Admin.txt`.

### D2. Apply into the existing `pAdminIP`

`ApplyAdminSettings` clears `pAdminIP`, then writes each parsed address as the same `unsigned int` the old parser produced. The admin accept path keeps its existing order:

1. reuse a slot already owned by `pAdmin[i].IP`;
2. otherwise search `pAdminIP` for the peer address.

`AcceptAdminConnection` no longer calls `ReadAdmin`.

### D3. Reload is security-only

DBSrv gains a console `reloadsecurity` command alongside `status`, `readmobbase` and `exportguildchamp`. It loads `settings.toml` into a temporary `Settings`, validates the whole document, applies only the admin list, and leaves PostgreSQL, content and logging settings untouched. A failed load logs the diagnostic and leaves the previous list in place.

### D4. Remove the file path

Delete `ReadAdmin`, the `Admin.txt` literal, the per-accept call and the documentation entry. `Admin.txt` becomes an import-only/obsolete file. The existing loopback test writes `Admin.txt`; it moves to the settings file.

## Risks / Trade-offs

- **Empty list locks out admins.** This matches the old missing-file behavior; the setting is documented as required for admin access.
- **No per-accept refresh.** A file edit no longer takes effect immediately; `reloadsecurity` is the explicit path. This is safer than a partial file read.
- **String validation.** The loader's generic string-array check only enforces count; the custom loop must produce the same actionable diagnostics as the rest of the settings loader.

## Migration Plan

1. Add the settings field, schema entry and validation.
2. Apply at boot and remove `ReadAdmin`/the per-accept read.
3. Add `reloadsecurity` and update the console help.
4. Convert the operator's `Admin.txt` entries to `admin_ips`, remove the file.
5. Run `--check-settings`, start DBSrv, verify an allowed and a rejected address.
6. Rollback is the previous binary plus `Admin.txt`.

## Impact

- `Code/config/Settings.{h,cpp}`, `Code/DBSrv/App.cpp`, `Code/DBSrv/Server.{h,cpp}`, `settings.sample.toml`, `docs/operations.md`, `tests/integration/dbsrv_loopback.ps1` and `tests/integration/dbsrv_db_paths.ps1`.
- Tests for valid/invalid/duplicate/over-limit lists and accepted/rejected admin connections.
