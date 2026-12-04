# Tasks

## 1. Storage and repository

- [x] 1.1 Add migration 3 creating `item_grants` (and an optional `admin_records` audit table) with indexes for pending grants.
- [x] 1.2 Add repository methods for donation adjustment, item-grant insert/claim/complete and optional audit records; use one transaction per operation.
- [x] 1.3 Add repository tests for donation, online grant, offline grant, full cargo, duplicate processing and rollback.

## 2. Donation and credentials

- [x] 2.1 Replace `_MSG_NPDonate`'s `ImportDonate` write with `AccountRepository::AddDonate`; verify the committed value survives a restart.
- [x] 2.2 Remove `CReadFiles::ImportDonate` and its timer call.
- [x] 2.3 Remove `CReadFiles::ImportUser`/`UpdateUser`; route password changes through the existing admin/`ChangePassword` path.
- [x] 2.4 Verify a failed donation/password transaction leaves the previous row and reports an error.

## 3. Item grants and capsules

- [x] 3.1 Replace the capsule put-in `ImportItem` write with an `item_grants` insert.
- [x] 3.2 Add a DBSrv grant processor: online delivery via `_MSG_DBSendItem`, offline `account_cargo` insert, full-cargo failure with a diagnostic.
- [x] 3.3 Mark grants applied/failed in the same transaction as the delivery/cargo mutation; avoid duplicate delivery on retry.
- [x] 3.4 Remove `CReadFiles::ImportItem`, its boot/timer calls and the `ImportItem` directory.
- [x] 3.5 Verify capsule put-in, online grant, offline grant and full-cargo scenarios.

## 4. Status, ranking, records and export

- [x] 4.1 Remove `UpdateConnection`/`UpdateConnectionData`, the `C:/wamp` path and the `dataNN.csv` writer.
- [x] 4.2 Remove `WriteRanking`; keep `RankingEntries` as the in-game source and expose the ranking through the documented SQL query.
- [x] 4.3 Replace `ProcessRecord`'s `Common/recordN` dump with the log sink or an audit table.
- [x] 4.4 Remove `DBExportAccount`, the `S:/export` path and the export-on-save/quit calls.
- [x] 4.5 Verify no `servNN.htm`, `dataNN.csv`, `Ranking.txt`, `recordN` or `S:/export` is created during a session.

## 5. Remove the bridge

- [x] 5.1 Delete `Code/DBSrv/CReadFiles.{h,cpp}` and remove all includes/calls from `App.cpp`, `Server.cpp` and `CRanking.cpp`.
- [x] 5.2 Remove `Import*`, `Error`, `servNN/update` and the legacy output paths from the DBSrv runtime tree and `docs/operations.md`.
- [x] 5.3 Keep `dbimport`/`LegacyImporter` as offline tools; update their help if they referenced the removed paths.

## 6. Raw SQL documentation

- [x] 6.1 Document `UPDATE accounts SET donate = donate + ...` with the `name_key` lookup.
- [x] 6.2 Document `account_cargo`/`character_inventory` item upserts and the free-position requirement.
- [x] 6.3 Document the bcrypt requirement for `password_hash` and point full account creation at `dbimport`/the admin path.
- [x] 6.4 Document the ranking and status queries and the `COPY`/`pg_dump` export path.
- [x] 6.5 Warn that direct SQL writes to an online account can be overwritten by the next save.

## 7. Verification

- [x] 7.1 Run both preset builds and all non-integration tests.
- [x] 7.2 Run DB integration tests for donation, grants and rollback.
- [x] 7.3 Run a DBSrv session that exercises donation, capsule put-in, ranking/status reads and a full-cargo grant; verify no legacy files appear.
- [x] 7.4 Run the documented SQL examples against a scratch database and verify the expected rows.

## Workflow follow-up

- Archive after review.
- If an external website still needs status/ranking files, add a separate explicit export command; do not restore automatic publishers.
