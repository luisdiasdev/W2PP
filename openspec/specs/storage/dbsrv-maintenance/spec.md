# storage/dbsrv-maintenance Specification

## Purpose

Keeps DBSrv's bulk maintenance on the PostgreSQL store: donation, credential and item-grant operations commit through repository transactions, ranking, status and audit data are available through documented SQL or explicit exports, and no runtime workflow depends on the retired file-drop bridge.

## Requirements

### Requirement: No runtime file-drop bridge

DBSrv SHALL NOT scan, read, create, modify or delete `Common/ImportItem`, `Common/ImportUser`, `Common/ImportDonate`, `Common/ImportDonateError`, `Common/Error`, `Common/serv<nn>/update`, `Common/Ranking.txt`, `Common/data<nn>.csv`, `Common/record<nn>`, `C:/wamp/www` or `S:/export` while serving game or admin traffic. These paths SHALL be removed from the runtime tree; any surviving operator workflow SHALL use PostgreSQL or the admin protocol.

#### Scenario: Import directories are ignored

- **GIVEN** a runtime tree with files under `Common/ImportItem` or `Common/ImportUser`
- **WHEN** DBSrv starts and runs
- **THEN** it does not scan or process them and does not move or delete them

#### Scenario: Status and ranking are not written

- **GIVEN** a running DBSrv
- **WHEN** the status/ranking timers would have fired
- **THEN** no `servNN.htm`, `dataNN.csv` or `Ranking.txt` is created or rewritten

#### Scenario: Record and export mirrors are not written

- **GIVEN** an admin record or a character save with export enabled
- **WHEN** DBSrv handles it
- **THEN** no `recordN` or `S:/export` file is written

### Requirement: Transactional admin mutations

Donation, credential and item changes previously driven by files SHALL be performed through a repository transaction. A failed transaction SHALL leave the previous committed account state intact and SHALL be reported to the caller or logged with the account identity.

#### Scenario: Donation is durable

- **GIVEN** an account with a committed donate value
- **WHEN** an admin donation is accepted
- **THEN** the new value is committed to `accounts.donate` and survives a DBSrv restart

#### Scenario: Password update is hashed

- **GIVEN** an admin password update for an account
- **WHEN** the update commits
- **THEN** `accounts.password_hash` contains a bcrypt hash produced by the server, not the plaintext or a file copy

#### Scenario: Failed update rolls back

- **GIVEN** a donation or password transaction that fails partway through
- **WHEN** the failure is returned
- **THEN** the previous committed row remains and no partial value is visible

### Requirement: Item grants without a filesystem queue

Item grants, including the capsule put-in reward, SHALL use a database-backed grant record or a direct repository/online delivery path. A grant SHALL be applied to the online character when possible; an offline or full-inventory grant SHALL be stored for the next login or reported as failed. No grant SHALL be written to `Common/ImportItem`.

#### Scenario: Online grant

- **GIVEN** an online character and a pending item grant
- **WHEN** DBSrv processes the grant
- **THEN** the item is delivered through the existing item message and the grant is marked applied

#### Scenario: Offline grant

- **GIVEN** an account that is offline with a free cargo position
- **WHEN** the grant is processed
- **THEN** the item is stored in `account_cargo` and the grant is marked applied

#### Scenario: Full inventory

- **GIVEN** an account with no free target position
- **WHEN** the grant is processed
- **THEN** the grant is marked failed with a diagnostic and no item is lost silently

#### Scenario: Capsule put-in creates no file

- **GIVEN** a character sealed into a soul capsule
- **WHEN** the capsule item is scheduled
- **THEN** no `Common/ImportItem` file is created

### Requirement: Status, ranking and audit access

Status and ranking SHALL be available through SQL queries or an explicit operator export, not through an automatic web/CSV publisher. Admin records SHALL go to the normal log sink or a database table, not `Common/recordN`. Account export SHALL use an explicit database export (`COPY`, `pg_dump` or a documented query), not the `S:/export` mirror.

#### Scenario: Ranking query

- **GIVEN** characters with experience values
- **WHEN** the operator runs the documented ranking query
- **THEN** the same ordered ranking rows are returned without touching `Ranking.txt`

#### Scenario: Status query

- **GIVEN** a running DBSrv
- **WHEN** the operator runs the documented status query
- **THEN** connection/account counts are available without writing HTML or CSV

#### Scenario: Audit record

- **GIVEN** an admin record message
- **WHEN** DBSrv handles it
- **THEN** the record is written to the log sink or audit table and no `recordN` file is created

### Requirement: Raw SQL operator documentation

The operations documentation SHALL include runnable PostgreSQL examples for the retired file drops: donation adjustment, item grant into cargo or inventory, password-hash replacement, ranking and status queries, and audit/account export. The documentation SHALL state that full account creation and password changes require the server (bcrypt) and that direct SQL writes can be overwritten by the online account cache unless the account is offline or the cache is refreshed.

#### Scenario: Donation SQL example

- **GIVEN** the operations documentation
- **WHEN** an operator needs to add donation credit
- **THEN** the documentation provides an `UPDATE accounts SET donate = donate + ...` example with the `name_key` lookup

#### Scenario: Item SQL example

- **GIVEN** the operations documentation
- **WHEN** an operator needs to grant an item
- **THEN** the documentation provides an `account_cargo`/`character_inventory` upsert example and names the free-position requirement

#### Scenario: Hash caveat

- **GIVEN** the operations documentation
- **WHEN** an operator looks for a password reset query
- **THEN** it explains that the value must be a bcrypt hash generated by the server and links to the `dbimport`/admin path for full account creation

#### Scenario: Ranking SQL example

- **GIVEN** the operations documentation
- **WHEN** an operator needs the ranking page data
- **THEN** it provides the ordered `characters` query that replaces `Ranking.txt`
