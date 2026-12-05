# Design

## Context

DBSrv's file bridge predates PostgreSQL. It covers four input queues, three outputs and two internal writes:

| Path | Producer | Consumer |
|---|---|---|
| `ImportUser/*` | operator/tool | `CReadFiles::ImportUser` every second |
| `servNN/update/*` | operator/tool | `CReadFiles::UpdateUser` every second |
| `ImportDonate/*` | `_MSG_NPDonate` or operator | `CReadFiles::ImportDonate` every 30 s |
| `ImportItem/*` | operator or capsule put-in | `CReadFiles::ImportItem` at boot and every 30 s |
| `Ranking.txt` | `CReadFiles::WriteRanking` | external website |
| `dataNN.csv`, `servNN.htm` | `UpdateConnection*` | external website |
| `recordN/*` | `ProcessRecord` | external audit tool |
| `S:/export/*` | `DBExportAccount` | external mirror |

The account repository already owns accounts, characters, cargo, inventory and credentials. The guild repository owns guild state. There is no reason for a second mutation path.

## Goals / Non-Goals

**Goals:**

- Remove every runtime dependency on the paths above.
- Keep donation, password and item-grant operations working through the repository/admin path.
- Preserve the online/offline item semantics.
- Give operators SQL replacements for the deleted file drops.

**Non-Goals:**

- Rebuilding the external website or NPTool.
- Adding an HTTP status endpoint.
- Changing the admin protocol or account schema beyond the additive grant/audit tables.
- Migrating the old files automatically; the import happens before cutover.

## Decisions

### D1. Donation goes through the repository

`_MSG_NPDonate` SHALL resolve the account and call a new `AccountRepository::AddDonate(account_id, amount)` inside one transaction. The in-memory `pAccountList` entry is refreshed when the account is loaded; no `ImportDonate` file is written.

If the admin supplies a donation for a currently offline account, the repository updates `accounts.donate` directly, which is already the durable field.

### D2. Password updates stay on the admin/repository path

`UpdateUser` is replaced by the existing `ChangePassword`/admin credential flow. A file containing plaintext passwords is not an acceptable interface. The operations documentation explains that raw SQL can replace `password_hash` only with a pre-generated bcrypt value.

### D3. Item grants use a database table

Add `item_grants`:

```sql
CREATE TABLE item_grants (
    grant_id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    account_id bigint NOT NULL REFERENCES accounts (account_id) ON DELETE CASCADE,
    character_id bigint REFERENCES characters (character_id) ON DELETE SET NULL,
    item_index smallint NOT NULL,
    effect0 smallint NOT NULL DEFAULT 0,
    effect1 smallint NOT NULL DEFAULT 0,
    effect2 smallint NOT NULL DEFAULT 0,
    state smallint NOT NULL DEFAULT 0, -- 0 pending, 1 applied, 2 failed
    created_at timestamptz NOT NULL DEFAULT now(),
    applied_at timestamptz,
    note text NOT NULL DEFAULT ''
);
```

`CFileDB` capsule put-in inserts a pending row instead of writing `ImportItem`. A DBSrv tick (or the next account load) processes pending rows:

1. If the account is online, send `_MSG_DBSendItem` to its server and mark applied.
2. Otherwise, load the account, find the first free `account_cargo` position, insert the item, save the account and mark applied.
3. If cargo is full, mark failed with a diagnostic; never drop the grant silently.

Operator item grants use the same table (or the documented `account_cargo` upsert for simple offline cases). This preserves the legacy online-first/offline-cargo behavior without a directory.

### D4. Status, ranking and audit become queries

- `UpdateConnection`/`UpdateConnectionData` are deleted. The operations docs provide SQL for online counts and account totals.
- `WriteRanking` is deleted. The docs provide an ordered `characters` query; `RankingEntries` remains the in-game source.
- `ProcessRecord` writes to the normal `Log` sink (or an optional `admin_records` table), not `Common/recordN`.
- `DBExportAccount` and `S:/export` are deleted; the docs give `COPY`/`pg_dump` examples.

If an external website still needs files, a future explicit `exportstatus`/`exportranking` command can write them on demand; this change does not keep an automatic publisher.

### D5. Remove the code and the paths

After the operations move:

- Delete `Code/DBSrv/CReadFiles.*` and its calls in `DBSrv/App.cpp`/`Server.cpp`.
- Delete `ProcessRecord`, `DBExportAccount` and the hard-coded `S:/export` path.
- Remove `_MSG_NPDonate`'s file write and the capsule `ImportItem` write.
- Remove `Import*`, `Error`, `servNN/update`, `Ranking.txt`, `dataNN.csv`, `recordN` and `S:/export` from the runtime tree and docs.
- Keep normal logs and the existing import tools (`dbimport`, `LegacyImporter`) as offline tools.

### D6. Raw SQL documentation

Add an operations section with:

- Donation:
  ```sql
  UPDATE w2pp.accounts
  SET donate = donate + 100, updated_at = now()
  WHERE name_key = convert_to(upper('ACCOUNT'), 'UTF8');
  ```
- Item grant:
  ```sql
  INSERT INTO w2pp.account_cargo
      (account_id, position, item_index, effect0, effect1, effect2)
  SELECT account_id, 0, 5338, 0, 0, 0
  FROM w2pp.accounts
  WHERE name_key = convert_to(upper('ACCOUNT'), 'UTF8')
  ON CONFLICT (account_id, position) DO UPDATE
  SET item_index = EXCLUDED.item_index,
      effect0 = EXCLUDED.effect0,
      effect1 = EXCLUDED.effect1,
      effect2 = EXCLUDED.effect2;
  ```
- Password caveat: `password_hash` must be a bcrypt hash; use the admin/`dbimport` path for plaintext input.
- Ranking:
  ```sql
  SELECT name, exp, class, level
  FROM w2pp.characters
  WHERE account_id IS NOT NULL
  ORDER BY exp DESC
  LIMIT 500;
  ```
- Status: counts from `accounts`, `characters` and `pg_stat_activity`.
- Audit/export: `COPY (SELECT ...) TO ...` or `pg_dump`.
- Cache warning: direct SQL changes to an online account can be overwritten by the next save; stop the account or use the admin path.

The examples use `name_key` because it is the normalized lookup column; `upper`/`convert_to` mirrors the server's ASCII uppercase normalization for simple names.

## Risks / Trade-offs

- **Item grant ordering.** A DB queue adds at-least-once semantics. The processing step must mark applied in the same transaction as the cargo insert to avoid duplicates.
- **Online cache.** Direct SQL updates to an online account can be overwritten by the next save. The docs call this out; admin operations should go through DBSrv.
- **Lost web integration.** The automatic HTML/CSV publisher disappears. The SQL queries preserve the data but not a ready-made file; a future explicit exporter can restore it.
- **Audit records.** Moving record dumps to logs changes their format; operators consuming `recordN` must adapt or ask for a table/export.
- **Capsule delivery.** This is the highest-risk part; the grant table must be tested with online, offline and full-cargo cases.

## Migration Plan

1. Add `item_grants` (and optional audit table) via migration 3; add repository methods.
2. Move donation, password and item paths; keep the old files untouched during the transition.
3. Add the grant processor and tests for online/offline/full.
4. Delete `CReadFiles`, the timers and the output paths.
5. Update docs with SQL examples and the cutover/rollback notes.
6. Rollback is the previous binary plus the old files; the new tables are additive.

## Impact

- `Code/storage/Schema.cpp`, `AccountRepository.*`, new grant/audit records; `Code/DBSrv/*`; `Code/Basedef.h` if a grant message is added; `docs/operations.md`; tests.
- No TMSrv changes beyond any existing item delivery message.
