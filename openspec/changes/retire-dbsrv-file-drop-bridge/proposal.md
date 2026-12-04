# Proposal

## Why

DBSrv still runs a filesystem work queue next to PostgreSQL:

- `CReadFiles::ImportUser`, `UpdateUser`, `ImportItem` and `ImportDonate` scan `Common/ImportUser`, `Common/servNN/update`, `Common/ImportItem` and `Common/ImportDonate` every second/30 seconds.
- `_MSG_NPDonate` writes a donation file (`DBSrv/Server.cpp:1031`) and the capsule put-in path writes an `ImportItem` job (`CFileDB.cpp:1775`).
- `UpdateConnection`/`UpdateConnectionData` publish `C:/wamp/www/servNN.htm` and `Common/dataNN.csv`.
- `WriteRanking` rewrites `Common/Ranking.txt`.
- `ProcessRecord` writes `Common/recordN/...`; `DBExportAccount` mirrors records to `S:/export/...`.
- The import/update code is a second, unversioned mutation path around the normalized PostgreSQL store and its in-memory account cache.

These files are neither content nor settings. They also create a consistency hazard: a file mutation can bypass the repository transaction and be overwritten by the next online save.

## What Changes

- Remove the runtime scans and the `_MSG_NPDonate`/capsule file writes.
- Move donation and password updates to `AccountRepository` operations called by the admin messages.
- Replace the item-grant queue with a database-backed grant table or a direct repository/online delivery path; remove the `ImportItem` directory.
- Remove the status HTML/CSV publisher, the automatic `Ranking.txt`, the `recordN` dumps and the `S:/export` mirror. Ranking and status remain available through documented SQL queries; an explicit export command may be added if needed.
- Remove `CReadFiles` from DBSrv once the last operation moves, and remove the import/update/error directories from the runtime tree.
- Document the raw-SQL equivalents for the retired file drops: donations, item grants, password hashes, ranking/status queries, audit/export and the limits (bcrypt hashes and the online cache).
- Keep normal logging (`./Log`, `./DayLog`) unchanged.

This change assumes `move-dbsrv-admin-allowlist-to-settings` has already removed `Admin.txt`.

## Capabilities

### New Capabilities

- `storage/dbsrv-maintenance`: database-backed bulk operations, status/ranking access and the removal of the file-drop bridge.

### Modified Capabilities

None.

## Impact

- Changed: `Code/DBSrv/{App,CFileDB,CRanking,CReadFiles,Server}.*`, `Code/storage/AccountRepository.*`, `Code/storage/Schema.cpp`, `Code/Basedef.h` if a grant/audit message is added, `docs/operations.md`, tests.
- Removed runtime paths: `Common/ImportItem`, `ImportUser`, `ImportDonate`, `ImportDonateError`, `Error`, `servNN/update`, `Ranking.txt`, `dataNN.csv`, `recordN`, `S:/export` and `C:/wamp/www`.
- Operator impact: replace file drops with SQL/admin calls; the documented SQL examples are the migration path.
- Database impact: one additive table for pending item grants (and an optional audit table); no destructive schema changes.
