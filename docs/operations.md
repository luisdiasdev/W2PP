# DBSrv operations (headless)

DBSrv is a console application. It opens no window and needs no desktop
session on Windows or on Linux. The listener ports are unchanged: game-server
`7514` and NP admin `8895`. On Linux the binary is `dbsrv`; the Windows name is
`dbsrv.exe`.

## Supported targets and build outputs

DBSrv and TMSrv build for Windows x64 and Linux x86_64, in Debug and Release.
The runtime tree, ports, `settings.toml`, content packs and record formats are
identical on both targets; only the directory the binaries land in differs:

| Target | Presets | Executables |
|---|---|---|
| Windows x64 | `windows-x64-debug`, `windows-x64-release` | `build/windows-x64-<config>/<Config>/tmsrv.exe`, `dbsrv.exe` |
| Linux x86_64 | `linux-x64-debug`, `linux-x64-release` | `build/linux-x64-<config>/tmsrv`, `dbsrv` |

No preset copies into a release tree: the build tree is the normal run location,
and `cmake --install <build-dir> --prefix <root>` is the only way to produce a
runnable tree. The installed layout is described in
[deployment-linux.md](deployment-linux.md).

Every process resolves one runtime root: `--root <dir>` when given, otherwise
the `W2PP_ROOT` environment variable, otherwise the parent of the executable's
directory, because the installed layout puts the binaries in `<root>/bin`. It
then changes its working directory to that root, so `settings.toml`, `data/`,
`logs/` and the runtime overrides files are always root-relative. An unusable
root fails startup with a diagnostic naming the directory.

Relative and case rules follow [platform-abstractions.md](platform-abstractions.md):
Linux file names are byte-exact, so a dated `logs/` entry is a real file rather
than a name containing a backslash.

### Version and deploy archive

Every binary answers `--version` (before reading settings, content or the
database) with the project version from `CMakeLists.txt`. On Linux x86_64 the
Release build also installs a deployable payload and packages it:

```bash
cmake --preset linux-x64-release
cmake --build --preset linux-x64-release
cd build/linux-x64-release && cpack   # w2pp-<version>-linux-x64.tar.gz
```

The archive carries the servers, the operator CLIs, `settings.sample.toml` and
the systemd units, and never carries `settings.toml`, a runtime overrides
document, logs, content, database dumps or credentials. Installing it as
services, the runtime tree it expects, the firewall posture, log retention, the
console FIFO, upgrades and rollback are covered in
[deployment-linux.md](deployment-linux.md).

## Settings document

Both servers read deployment and gameplay settings from one operator-owned
TOML document, `settings.toml`, at the runtime root. A documented template
lives at `settings.sample.toml` in the repository root; copy it to
`<root>/settings.toml`. The document has six sections: `config_version`,
`[server_list]`, `[content]`, `[logs]`, `[dbsrv]` and `[tmsrv]`. Each
process reads the whole document and validates its own required sections; the
shared server list and the log policy are parsed by both.

Resolution order is:

1. built-in defaults (the values the legacy server generated when its file was
   absent),
2. the value in `settings.toml`,
3. the documented environment variable.

Environment overrides:

| Key | Environment | Default |
| --- | --- | --- |
| `dbsrv.host` | `W2PP_PG_HOST` | `127.0.0.1` |
| `dbsrv.port` | `W2PP_PG_PORT` | `5432` |
| `dbsrv.database` | `W2PP_PG_DATABASE` | `w2pp` |
| `dbsrv.user` | `W2PP_PG_USER` | `w2pp` |
| (connection password) | `W2PP_PG_PASSWORD` or `PGPASSWORD` | none |
| `dbsrv.sslmode` | `W2PP_PG_SSLMODE` | `prefer` |
| `dbsrv.connect_timeout_seconds` | `W2PP_PG_CONNECT_TIMEOUT` | `10` |
| `dbsrv.statement_timeout_ms` | `W2PP_PG_STATEMENT_TIMEOUT_MS` | `5000` |
| `dbsrv.lock_timeout_ms` | `W2PP_PG_LOCK_TIMEOUT_MS` | `2000` |
| `dbsrv.bcrypt_cost` | `W2PP_BCRYPT_COST` | `12` |
| `dbsrv.auth_max_failures` | `W2PP_AUTH_MAX_FAILURES` | `5` |
| `dbsrv.auth_lockout_seconds` | `W2PP_AUTH_LOCKOUT_SECONDS` | `900` |
| (redirect password) | `W2PP_REDIRECT_PASSWORD` | none |

The validation rules are strict and produce one diagnostic naming the file,
key, position and accepted range:

- unknown keys and missing required sections are rejected;
- `config_version` must be `1`; a newer value instructs the operator to upgrade
  the binary;
- integers are range-checked against the legacy bounds (for example
  `dbsrv.port` 1-65535, `dbsrv.bcrypt_cost` 10-14, `dbsrv.auth_max_failures`
  1-1000, `tmsrv.game.party_bonus` 50-200, `tmsrv.game.drop_bonus` 64 values in
  0-9999);
- the server list accepts at most 10 groups and 10 game servers per group;
  entries beyond the limit fail startup instead of being truncated;
- `[tmsrv.game.treasure]` entries accept exactly five item and rate values;
- `[tmsrv.security.mac_block]` accepts at most 200 entries and each `address`
  has exactly four octets in 0-255;
- `[logs] keep_days` accepts 1-3650 and `[logs] max_file_mb` accepts 1-1024;
- `[dbsrv] admin_ips` accepts at most 10 entries; each entry must be a
  dotted-quad IPv4 address, and malformed, out-of-range or duplicate entries
  fail startup with the entry index;
- the PostgreSQL and redirect passwords are not accepted from the document.

Values the servers change at runtime are stored in one process-owned document
each, `dbsrv.runtime.toml` and `tmsrv.runtime.toml` at the runtime root (written
with a temp-file-and-rename), and overlaid on `settings.toml` at boot. Each
process reads and writes only its own file, so the two servers can share a root
without either losing the other's values. `settings.toml` is never rewritten by
a server.

The loader rejects unknown keys and out-of-range values, so a typo in a
log or content path fails startup instead of being silently ignored. When the
`[logs]` section is omitted the servers use `keep_days = 14` and
`max_file_mb = 64`.

Validate a document without starting a listener or connecting to a database:

```powershell
.\dbsrv.exe --check-settings
.\tmsrv.exe --check-settings
```

The check mode loads and validates the same document as a normal startup and
exits `0` when valid or non-zero with the startup diagnostic when invalid.

## Content packs

Gameplay content is read from a versioned pack, never from the legacy files
at runtime. The `[content]` section names the content root, the manifest path
relative to that root and whether integrity hashes are verified:

```toml
[content]
root = "data"
manifest = "manifest.toml"
verify_hashes = false
```

Paths resolve relative to the runtime root, so the defaults above read
`<root>/data/manifest.toml`. The defaults are used when the section is absent.
A manifest at the resolved path is mandatory: a
missing manifest, a missing required pack or an unreadable pack is a startup
failure with the resolved path in the diagnostic. There is no fallback to the
legacy files.

`content/manifest.toml` lists each pack with its file name, record count and
SHA-256. Both servers require `effects`, `guilds`, `init_items`, `items` and
`skills`; TMSrv additionally requires `rates`, `level_items`, `castle_quests`,
`messages`, `mob_names`, `mobs`, `summons`, `spawns` and `merchants`, and DBSrv
additionally requires `base_mobs`. A manifest may list packs for the other
process; each process loads only its required set and reports the content
version and manifest path in the startup log and `status` snapshot.

Validate the pack before starting either server:

```powershell
.\dbsrv.exe --check-content
.\tmsrv.exe --check-content
```

The check mode loads and validates every required pack and exits without binding
a listener, connecting to the database or writing a file. It produces the same
diagnostic a normal startup would.

### Migrating a legacy tree

`content-pack` converts the legacy files once and never modifies the source:

```powershell
content-pack migrate --source <legacy root> --output <content root> --dry-run
content-pack migrate --source <legacy root> --output <content root>
content-pack verify  --source <legacy root> --content <content root>
content-pack lint    --content <content root>
content-pack build --client --content <content root> --output <client dir>
```

The legacy root contains `ItemEffect.h`, `Guilds.txt`, `InitItem.csv`,
`LevelItem.txt`, `itemlist.csv`, `extraitem.csv`, `SkillData.csv`,
`Language.txt`, `MobName.txt`, `NPCGener.txt`, the `npc/`, `Boss/`/`boss/`,
`BaseSummon/` and `BaseMob/` directories,
`Settings/{SancRate,QuestsRate,CompRate,CastleQuest,MobMerc}.txt`,
`heightmap.dat` and `AttributeMap.dat`. `migrate` reports every record as
`mapped`, `defaulted` or `rejected`, reports every `extraitem.csv` override,
exits non-zero when any record is rejected, and refuses to overwrite existing
pack files. Two migrations of the same input are byte-identical. `verify`
compares the effective legacy values with the pack and reports the first
mismatch; `lint` checks ranges and referential rules across
the pack set. Legacy item aliases that the effects header may omit are resolved
to their canonical entries: `EF_MONTH` is `EF_WDAY` (106) and `EF_MINUTE` is
`EF_MIN` (108).

Mobs are written to `mobs.toml` under the `npc` and `boss` namespaces.
`Boss/` and `boss/` collapse into one `boss` namespace: identical duplicates
are merged and a file pair with different bytes is reported as a collision and
rejected. `BaseSummon/` becomes `summons.toml` (slots 0-49),
`BaseMob/{TK,FM,BM,HT}` becomes `base_mobs.toml` (classes 0-3) and
`NPCGener.txt` becomes `spawns.toml`. Spawn generators keep their legacy
indices, reference mobs by `npc` name and leave the optional fight/flee/die
actions empty until an operator fills them in.

`Settings/MobMerc.txt` becomes `merchants.toml`. The converter numbers merchants
by section order, reads the whole `Item_n: index e0 v0 e1 v1 e2 v2 - stock`
line, keeps sparse item slots and rejects data before the first section,
duplicate item slots and more than 128 sections. `renew_seconds` and
`reborn_seconds` are stored as literal seconds: the legacy loader multiplied
the file value by two, but `86400` now means one day. A merchant's generator is
validated against the spawns pack, and `lint` warns when the mob name is absent
from the `npc` mobs pack (the runtime links by generator, not by name).

Three legacy mob layouts are accepted: the current 816-byte `STRUCT_MOB`, the
756-byte 2023-era `STRUCT_MOB_OLD`, and a 920-byte variant that appends 164
bytes of client-only data to the old layout. The converter maps the effective
fields and ignores the appended block; any other record size is rejected with
the accepted sizes. Stale data is normalized while migrating and reported as
`defaulted`: equipment or carry item indexes outside the item table are
dropped, negative experience values are cleared, and `NPCGener.txt` names are
matched to the exact pack key (Windows ignores trailing dots and case), so a
reference such as `Cap.Explor.` resolves to `Cap.Explor`. Legacy sentinel
values in spawn timing and segment coordinates (for example `-1`) are
preserved.

`migrate` also writes `client.toml`, which records the `item.salt` and
`skill.salt` values it captured from an existing `ItemList.bin`/`SkillData.bin`
or the fixed default `0` when those files are absent. `build --client` loads
the pack, applies the merged item table (base plus extra overrides), the skill
table, the message table and the initial-item table, and writes the client
files to `--output`:

```
ItemList.bin   # 6500 x STRUCT_ITEMLIST, XOR 0x5A, trailing salt
SkillData.bin  # 250 x STRUCT_SPELL, XOR 0x5A, trailing salt
ItemCSum.h     # #define ITEM_CHECKSUM <9-period checksum>
SkillCSum.h    # #define SKILL_CHECKSUM <9-period checksum>
UI/strdef.bin  # 2000 x 128 message bytes, XOR 0x5A, trailing 32-bit checksum
InitItem.bin   # 256 x STRUCT_INITITEM, XOR 0xFF, no trailer
```

Only the item and skill artifacts carry a salt; `client.toml` covers those two
and the message and initial-item formats have no salt. The servers never create
or rewrite these files. Regenerate them after any item, skill, message or
initial-item pack change and deploy the result with the client.

TMSrv map data becomes `maps.toml` plus two binary sidecars under
`<content root>/maps/`. The migration looks for case-insensitive
`heightmap.dat` and `AttributeMap.dat` names in the legacy root and the common
`TMSRV/Run` locations, reports the file it used, and rejects conflicting copies
with different bytes. Sidecar paths must stay below the pack root; the loader
verifies the declared size and SHA-256 before TMSrv applies the bytes. A pack
without valid map sidecars fails TMSrv startup, so run the migration before
replacing `heightmap.dat`/`AttributeMap.dat`.

### Reload rules

`readguildname` rebuilds the guild tables from the current manifest,
`reloadmob` reloads the spawns pack, `reloadmobmerchant` reloads the merchants
pack and `readmobbase` reloads the base-mob pack. Each one validates the new
pack and swaps the live tables only when it loads; a failed reload keeps the
previous data. Live mobs keep the `STRUCT_MOB` copies they were spawned with, so
a spawn change affects subsequent spawns. A merchant reload resets stock from
the pack, matching a boot load. `effects`, `rates`, `init_items`,
`level_items`, `castle_quests`, `items`, `skills`, `messages`, `mob_names`,
`mobs` and `summons` are boot-only: a reload request is rejected with a
diagnostic and the current tables remain in use. Rollback is the previous
binary plus the untouched legacy tree.

## Credential hashing policy

DBSrv stores only BCrypt hashes of account passwords and numeric secure
tokens. Hashing is confined to DBSrv; TMSrv forwards the submitted bytes
unchanged. New hashes use the `$2b$` format with a fresh per-credential salt,
and verification accepts `$2a$`/`$2b$`. A successful verification upgrades a
hash whose cost is below the current policy inside the same transaction.

Configuration (all values can be overridden by the listed environment
variable):

| Key in `settings.toml` | Environment override | Default | Meaning |
| --- | --- | --- | --- |
| `dbsrv.bcrypt_cost` | `W2PP_BCRYPT_COST` | `12` | BCrypt log2 cost; accepted range 10-14. A value outside the range makes DBSrv refuse to start. |
| `dbsrv.auth_max_failures` | `W2PP_AUTH_MAX_FAILURES` | `5` | Consecutive failed password/token verifications before lockout. |
| `dbsrv.auth_lockout_seconds` | `W2PP_AUTH_LOCKOUT_SECONDS` | `900` | Lockout window; durable in the database across restarts. |

Failed and locked verifications append a row to `credential_events` with the
account id, credential kind and timestamp. No password, token, hash or
submitted value is written to that table, the logs, exports or admin replies.

The numeric secure token is only 4-6 digits, so its hash is guessable offline
if the database leaks even at cost 12. BCrypt and the per-account lockout make
online guessing impractical, but operators should prefer 6-digit tokens, keep
database access restricted and treat the cost factor as a floor. A
server-side pepper remains a possible follow-up.

## Admin allowlist

The NP admin port accepts connections only from the addresses in
`[dbsrv] admin_ips`:

```toml
[dbsrv]
admin_ips = ["127.0.0.1", "10.0.0.5"]
```

At most 10 entries are accepted. Each entry must be a dotted-quad IPv4 address;
duplicates are rejected after normalization. An absent or empty list admits no
admin address, matching a missing legacy `Admin.txt`. DBSrv never reads
`Admin.txt` at runtime.

Convert a legacy `Admin.txt` before removing the file. The leading index is not
used: entries are applied in document order.

```text
0 127.0.0.1
1 10.0.0.5
```

becomes

```toml
[dbsrv]
admin_ips = ["127.0.0.1", "10.0.0.5"]
```

The list is applied at boot before the admin listener starts. The
`reloadsecurity` console command re-reads and validates `settings.toml`, then
atomically replaces only the allowlist; a failed load logs the diagnostic and
keeps the previous list. PostgreSQL, redirect, content and gameplay values are
not changed.

## PostgreSQL storage

DBSrv uses PostgreSQL 19 as the only writable store for accounts, characters,
cargo, affects, soul capsules and guild world state; it never reads or writes
`./account`, `./char` or `./capsule` while serving game or admin traffic. A
running PostgreSQL 19 instance, the schema and a completed import are startup
prerequisites.

Guild state is owned by DBSrv in six tables. TMSrv never opens a database
connection; it receives a snapshot over the DB link after `_MSG_DBSetIndex` and
stages it until the ready marker arrives.

| Table | Key | Contents |
| --- | --- | --- |
| `guild_state` | `(group_id, server_id)` | Counter and last accepted revision. |
| `guild_zone` | `(group_id, server_id, zone_id)` | Castle owner, challenger, tax, clan, victory and challenge bid. |
| `guild_info` | `(group_id, guild_id)` | Fame, clan and citizen. The guild id embeds the server index. |
| `guild_relation` | `(group_id, guild_id, kind)` | War (`kind=0`) and ally (`kind=1`) target. |
| `guild_name` | `(group_id, server_id, guild_id)` | Runtime name override over `guilds.toml`. |
| `guild_transfer` | `(group_id, sequence)` | Guild item-transfer remap. |

Counters, zones and challenge bids stay scoped per `(group, server)`, matching
the legacy files. Guild info and relations are group-wide because the guild id
already embeds the game-server index; name overrides are per `(group, server,
guild)`. TMSrv sends a complete, revisioned update after each counter, zone or
bid change. DBSrv persists it in one transaction, ignores revisions that are
not newer than the stored row, and acknowledges the accepted revision; a
failed write leaves the state dirty so TMSrv retries. Guild info, relations,
names and transfers are written through and retried from DBSrv's pending set.

`settings.toml`'s `[dbsrv]` section holds the PostgreSQL connection values.
Every key has an environment override:

| Key | Environment | Default | Meaning |
| --- | --- | --- | --- |
| `dbsrv.host` | `W2PP_PG_HOST` | `127.0.0.1` | Server host. |
| `dbsrv.port` | `W2PP_PG_PORT` | `5432` | Server port. |
| `dbsrv.database` | `W2PP_PG_DATABASE` | `w2pp` | Database name. |
| `dbsrv.user` | `W2PP_PG_USER` | `w2pp` | Runtime DML role. |
| `dbsrv.sslmode` | `W2PP_PG_SSLMODE` | `prefer` | libpq `sslmode`. |
| `dbsrv.connect_timeout_seconds` | `W2PP_PG_CONNECT_TIMEOUT` | `10` | Connection timeout, seconds. |
| `dbsrv.statement_timeout_ms` | `W2PP_PG_STATEMENT_TIMEOUT_MS` | `5000` | Per-statement timeout. |
| `dbsrv.lock_timeout_ms` | `W2PP_PG_LOCK_TIMEOUT_MS` | `2000` | Lock wait timeout. |

The database password is never written to `settings.toml`. Set
`W2PP_PG_PASSWORD`, `PGPASSWORD`, or use a libpq password file.

At startup DBSrv connects, verifies the schema contract, applies pending
migrations (advisory-locked), requires `store_metadata.import_state =
'complete'`, and only then starts listening. An unreachable database, rejected
credentials, a newer schema contract, a failed migration or a pending import
each exit non-zero with a message naming the problem; there is no fallback to
the legacy files.

Operator-visible admin changes: the NP account information reply carries an
empty password field, and the reported state is the explicit account state
(0 normal, 1 blocked, 2 deleted, 3 disabled) with a dated block also reported
as 1. Saving from the admin tool cannot overwrite a stored hash.

## Raw SQL operations

DBSrv no longer watches import directories or writes status, ranking, audit or
export files. The replacements are ordinary PostgreSQL statements. Run them as
the runtime DML role (or a role with the same grants), with
`SET search_path TO w2pp, public;` or the `w2pp.` prefix shown below. Name
columns are `bytea`; the `convert_to(upper(...), 'UTF8')` expression matches the
server's ASCII uppercase `name_key` lookup for simple names.

### Donation

```sql
UPDATE w2pp.accounts
SET donate = donate + 100, updated_at = now()
WHERE name_key = convert_to(upper('ACCOUNT'), 'UTF8');
```

This is the durable equivalent of the retired `ImportDonate` drop. DBSrv's
`_MSG_NPDonate` path uses the same committed field and also refreshes an online
session. A negative amount is refused by the server path; adjust a mistaken
credit with a second positive/negative statement only while the account is
offline.

### Item grants and item upserts

DBSrv keeps the item-grant queue in `item_grants`. `state` is `0` pending, `1`
applied and `2` failed. The capsule put-in path inserts a pending row; the
one-second tick delivers it online (`_MSG_DBSendItem`) or, for an offline
account, inserts it into the first free `account_cargo` position and marks the
grant applied in the same transaction. A full cargo marks the grant failed with
a `note` instead of dropping the item.

To inspect pending or failed grants:

```sql
SELECT g.grant_id, a.name, g.item_index, g.state, g.created_at, g.note
FROM w2pp.item_grants g
JOIN w2pp.accounts a ON a.account_id = g.account_id
ORDER BY g.grant_id DESC;
```

Cargo positions are `0`-`127` and character inventory positions are `0`-`63`;
an empty slot has no row. Inserting into an occupied position replaces the
item, so find a free position first. The `effect0..2` columns hold the packed
16-bit item effect value (effect byte in the low byte, value byte in the high
byte). The column is a signed `smallint`, so a packed value with the high bit
set is written as its negative two's-complement value, exactly as the server
stores it.

```sql
-- First free cargo position, then the item at that position.
INSERT INTO w2pp.account_cargo
    (account_id, position, item_index, effect0, effect1, effect2)
SELECT a.account_id, free.position, 5338, 0, 0, 0
FROM w2pp.accounts a
CROSS JOIN LATERAL (
    SELECT p AS position FROM generate_series(0, 127) AS p
    WHERE NOT EXISTS (
        SELECT 1 FROM w2pp.account_cargo c
        WHERE c.account_id = a.account_id AND c.position = p)
    ORDER BY p
    LIMIT 1
) AS free
WHERE a.name_key = convert_to(upper('ACCOUNT'), 'UTF8');
```

```sql
-- Explicit position: replace only when the position is already yours.
INSERT INTO w2pp.account_cargo
    (account_id, position, item_index, effect0, effect1, effect2)
VALUES ((SELECT account_id FROM w2pp.accounts
         WHERE name_key = convert_to(upper('ACCOUNT'), 'UTF8')),
        0, 5338, 0, 0, 0)
ON CONFLICT (account_id, position) DO UPDATE
SET item_index = EXCLUDED.item_index,
    effect0 = EXCLUDED.effect0,
    effect1 = EXCLUDED.effect1,
    effect2 = EXCLUDED.effect2;
```

```sql
-- Character inventory uses the same free-position rule (0-63).
INSERT INTO w2pp.character_inventory
    (character_id, position, item_index, effect0, effect1, effect2)
VALUES ((SELECT character_id FROM w2pp.characters
         WHERE name_key = convert_to(upper('CHARACTER'), 'UTF8')),
        0, 5338, 0, 0, 0)
ON CONFLICT (character_id, position) DO UPDATE
SET item_index = EXCLUDED.item_index,
    effect0 = EXCLUDED.effect0,
    effect1 = EXCLUDED.effect1,
    effect2 = EXCLUDED.effect2;
```

For an online delivery that goes through the game server rather than cargo,
queue the same item instead:

```sql
INSERT INTO w2pp.item_grants (account_id, item_index, note)
SELECT account_id, 5338, 'operator grant'
FROM w2pp.accounts
WHERE name_key = convert_to(upper('ACCOUNT'), 'UTF8');
```

### Password hashes

`accounts.password_hash` must be a BCrypt hash generated by the server. Plain
text, MD5 and the legacy file format are rejected by login. There is no safe
raw-SQL way to set a known plaintext password, because the salt and cost belong
to the server policy. Full account creation remains
`dbimport --source <legacy root>`; password resets go through the repository
credential path (`AccountRepository::ChangePassword`, used by a server-side
admin tool) or `dbimport` for an import. The NP account save deliberately
preserves the stored hash and cannot set a plaintext password. A raw update is
only appropriate when copying a hash that was already produced by DBSrv:

```sql
-- Only with a pre-generated BCrypt value, never plaintext.
UPDATE w2pp.accounts
SET password_hash = '$2b$12$<generated-hash>', updated_at = now()
WHERE name_key = convert_to(upper('ACCOUNT'), 'UTF8');
```

Full account creation remains `dbimport --source <legacy root>` (followed by
the admin flow for changes) and is described in the cutover runbook.

### Ranking

The in-game ranking remains loaded from `characters`/`character_extras`. The
retired `Ranking.txt` publisher used the same legacy selection window (accounts
updated in the previous month, or since January in January) and excluded
admin-level characters:

```sql
SELECT c.name, c.exp, c.current_level, c."class", e.class_master
FROM w2pp.accounts a
JOIN w2pp.characters c ON c.account_id = a.account_id
JOIN w2pp.character_extras e ON e.character_id = c.character_id
WHERE a.updated_at >= (CASE WHEN extract(month FROM now()) = 1
                            THEN date_trunc('year', now())
                            ELSE date_trunc('month', now()) - interval '1 month'
                       END)
  AND length(c.name) > 0
  AND c.base_level < 1000
ORDER BY c.exp DESC
LIMIT 500;
```

Names are raw legacy bytes. Use `convert_from(c.name, 'EUC_KR')` when the
client encoding is known to be CP949.

### Status

There is no HTML/CSV publisher. Check connection and account counts directly:

```sql
SELECT count(*) AS accounts FROM w2pp.accounts;
SELECT count(*) AS live_characters FROM w2pp.characters
WHERE account_id IS NOT NULL;
SELECT count(*) AS sessions FROM pg_stat_activity
WHERE datname = current_database();
SELECT pid, usename, client_addr, state, query_start
FROM pg_stat_activity
WHERE datname = current_database()
ORDER BY query_start;
```

The per-game-server online count is kept by the game server, not PostgreSQL;
`pg_stat_activity` reports DB connections, not in-game characters.

The retired `servNN.htm` publisher wrote one line per game server every 30
seconds: `-1` for an idle slot, otherwise the population estimate. The estimate
was inflated (`(4 * Count / 3) + rand() % 4`), so it was never an exact count.
`dataNN.csv` appended the 15-minute peak per server. Neither file has a
replacement and DBSrv no longer writes them. The live per-game-server count is
available only from the DBSrv `status` console command, which prints `users N`
for each connected game server; a website that still needs an online counter
must take it from that command or maintain its own source.

### Audit and export

Admin `_MSG_MessageDBRecord` records go to the normal `./Log` sink instead of
`Common/recordN`; search the log for the account name or use your log pipeline.

Account export is explicit and operator-owned. `COPY` writes CSV on the client
or server, and `pg_dump` writes a restorable schema:

```sql
COPY (SELECT account_id, convert_from(name, 'EUC_KR') AS name,
             convert_from(real_name, 'EUC_KR') AS real_name,
             coin, donate, state, created_at, updated_at
      FROM w2pp.accounts ORDER BY account_id)
TO STDOUT WITH (FORMAT csv, HEADER true);
```

```text
pg_dump -h 127.0.0.1 -U w2pp -d w2pp --schema=w2pp -f w2pp-export.sql
```

`dbimport --legacy-export <dir>` remains the offline tool for writing the old
`STRUCT_ACCOUNTFILE`/capsule tree from the database.

> **Online cache warning.** DBSrv holds the selected account in memory. A direct
> SQL write to an account that is currently online can be overwritten by that
> session's next save. Stop the account (or make it save and disconnect) before
> changing `accounts.donate`, cargo, inventory or character rows directly, or
> use the admin protocol, which updates both the database and the live session.

## Legacy cutover runbook

The new binaries read `settings.toml` only. A legacy tree is converted once
with `settings-migrate`; the legacy files are read but never modified, so a
binary swap remains a valid rollback.

1. Stop the old servers and copy the deployment tree. Keep `Config.txt`,
   `serverlist.txt`, `localip.txt`, `biserver.txt`, `redirect.txt`,
   `gameconfig.txt`, `./account`, `./char` and `./capsule` untouched.
2. If the tree has `redirect.txt`, set `W2PP_REDIRECT_PASSWORD` for the
   migration. The legacy password cannot be represented in the document.
3. Dry-run and review the per-key report:
   `settings-migrate --source <tree> --output <root> --dry-run`
   then write it: `settings-migrate --source <tree> --output <root>`.
   The command writes `<root>/settings.toml`, `<root>/dbsrv.runtime.toml` and
   `<root>/tmsrv.runtime.toml`.
   Every key is reported as `mapped`, `defaulted` or `rejected`. Any
   `rejected` entry (an out-of-range legacy value, a missing server list or an
   unset redirect password) makes the command exit non-zero and no files are
   written. Re-running against a migrated tree refuses to overwrite the
   existing files.
4. Provision PostgreSQL 19, a database and a runtime DML role. Put the
   password in `W2PP_PG_PASSWORD`. The generated `settings.toml` carries the
   converted connection keys; environment overrides still apply.
5. Validate both documents before starting anything:
   `dbsrv --root <root> --check-settings` and `tmsrv --root <root> --check-settings`.
6. Import the legacy player trees with the settings source:
   `dbimport --root <root> --source <legacy root> --dry-run --report import-dry.txt`
   then `dbimport --root <root> --source <legacy root> --report import.txt`.
   `--root` reads `<root>/settings.toml`; `--settings <file>` overrides it.
   A successful run reports `result=complete`, sets `import_state = complete`
   and seeds the capsule sequence above the imported maximum.
7. Import the legacy guild files from the legacy `Common` directory:
   `dbimport --root <root> --guild-state <legacy root>/Common --dry-run --report guild-import-dry.txt`
   then without `--dry-run`. The run maps `Guild_<group>_<server>.txt`,
   `Chall_<group>_<server>.txt`, `GuildInfo` and `Trans.txt`; a missing optional
   file is reported as `defaulted`, a malformed or out-of-range record is
   rejected and exits non-zero, and a group that already has guild rows is
   refused unless `--replace` is given. Without the prior account import use
   `--empty` instead of `--source`.
8. Start the new DBSrv, then TMSrv. DBSrv refuses to start if `import_state`
   is not complete. TMSrv keeps guild creation, challenges, taxes and castle
   capture disabled until DBSrv sends the snapshot and ready marker; it logs
   `guild state applied` when the snapshot is live. Smoke test with
   `db_login_probe 127.0.0.1 7514 <account> <password>` (exit 0 admitted,
   2 credential/state refusal, 3 connect failure), then check save, capsule
   put-in/take-out and the ranking report.
9. Cut over: the new binaries are the only writers. `settings.toml` and the two
   runtime overrides documents are operator-owned; the servers only write their
   own overrides file. Archive the legacy
   tree after the observation window. Keep the legacy guild files for rollback;
   they are never rewritten.

Rollback:

- Before cutover: stop the new binaries and start the previous binaries
  against the untouched legacy tree. The legacy files were not modified.
- After cutover: run `dbimport --legacy-export <restore dir>` to write the
  previous binary's layout (including a `Config.txt` with `Sapphire` and
  `LastCapsule`), then start the previous binaries on that tree. Credentials
  are intentionally absent from the export, so reset affected passwords
  through the admin flow if rollback is required.


## Runtime tree

Both servers share one runtime root. The process resolves it (`--root`, then
`W2PP_ROOT`, then the parent of the executable's directory) and changes its
working directory there, so every path below is root-relative:

```
<root>/
  bin/dbsrv            # dbsrv.exe on Windows
  settings.toml        # operator-owned (template: settings.sample.toml)
  dbsrv.runtime.toml   # server-owned overrides; created on first change
  logs/                # dbsrv-server-YYYYMMDD.log, dbsrv-day-YYYYMMDD.log
  data/                # content root
    manifest.toml      # generated by content-pack migrate
    effects.toml
    guilds.toml
    init_items.toml
    items.toml
    skills.toml
    base_mobs.toml     # classes 0-3
    client.toml        # client artifact salts
```

The retired `Import/Item`, `Import/User` and `Import/Donate` drop
directories, `Ranking.txt`, `dataNN.csv`, `servNN.htm`, `recordN` and the
`S:/export` mirror are not read or created by DBSrv. Item grants and admin
mutations go through PostgreSQL; see [Raw SQL operations](#raw-sql-operations).

The legacy `BaseMob/` directory and the other legacy content files
(`ItemEffect.h`, `InitItem.csv`, `Guilds.txt`, `itemlist.csv`, `extraitem.csv`
and `SkillData.csv`) are not read at runtime; they are only inputs to
`content-pack migrate` (or kept for rollback to the previous binary).

`GuildInfo`, `Guild_<group>_<server>.txt`, `Chall_<group>_<server>.txt` and
`Trans.txt` are import-only inputs for `dbimport --guild-state`. DBSrv does not
read or rewrite them; `GuildChamp_<group>_<server>.txt` is no longer produced
automatically. Use the DBSrv console command
`exportguildchamp <path> [server]` to render the five city lines from the
database on demand.

Paths use the platform separator. Linux uses forward slashes and case-sensitive
file names; Windows keeps its case-insensitive lookup.

The servers own their log files. Each sink writes
`logs/<instance>-<sink>-YYYYMMDD.log` (`instance` is `dbsrv` or `tmsrv`; `sink`
is `server`, `day`, `chat` or `item`), appends for the whole day, and rolls to
the next day's file when the date changes or into a `.1`, `.2` … continuation
file when the day's file reaches `[logs] max_file_mb`. The `logs/` directory is
created when it is missing. Closed files older than `[logs] keep_days` are
deleted in-process, so the deployment ships no rotation script or timer and
never compresses history; see
[deployment-linux.md](deployment-linux.md#logs-and-retention).

A missing `base_mobs` pack or `settings.toml` is fatal: the server writes a
diagnostic and exits non-zero. A missing `dbsrv.runtime.toml` is normal; it is
created on the first runtime change.

`[server_list]` describes the groups. Each group's `address` is matched against
the machine's local IPv4 addresses; `game_servers` entries are the game-server
addresses admitted from that address. The loopback address `127.0.0.1` is
always considered a local address so a self-contained test tree can select
group 0.

## Starting

```powershell
Set-Location <exe dir>
.\dbsrv.exe
```

```bash
cd <exe dir>
./dbsrv
```

`dbsrv --version` prints the installed version without reading `settings.toml`,
loading content or connecting to the database.

The process runs until a shutdown command or signal. Startup diagnostics and
warnings go to the log and to standard error.

## Console commands

The console thread is started only when stdin is a terminal. Set
`W2PP_FORCE_CONSOLE=1` on Windows or Linux to feed commands through a pipe or
FIFO in scripted runs.

| Command | Action |
|---|---|
| `status` | Prints the current group, local IP, game-server slots/open state and admin slots. |
| `reloadsecurity` | Re-reads and validates `settings.toml`, then replaces only the admin allowlist. A failed reload logs the diagnostic and keeps the previous list; PostgreSQL, redirect, content and gameplay values are unchanged and no file is written. |
| `readmobbase` | Reloads the `base_mobs` pack for subsequent character creation; a failed reload keeps the previous base set. |
| `exportguildchamp <path> [server]` | Writes the five city, guild-name and guild-mark lines from the guild tables for the given game-server slot (default 0). It never changes guild state. |
| `quit` | Graceful shutdown. |

The former window menu has no replacement for window painting; status is text.

## Shutdown and exit codes

`quit`, `Ctrl+C`, `SIGINT` and `SIGTERM` use the same path: stop the listeners,
close the game/admin/redirect links, retry any pending guild writes and the
daily logs, flush and close the log file, then exit with status `0`. A boot failure (missing base
set, missing/invalid `settings.toml`, server-list mismatch, listener bind
failure) logs a diagnostic and exits non-zero. Runtime changes (`Sapphire`) are
persisted to `dbsrv.runtime.toml` as they happen, never on shutdown. Signals are
handled through
asio; no window or desktop session is involved.

## Loopback verification

`tests/integration/dbsrv_loopback.ps1` builds a minimal runtime tree, starts
DBSrv, and verifies:

- a game-server connection from loopback is accepted and receives the initial
  DB signals;
- an admin connection from an address listed in `dbsrv.admin_ips` is accepted
  and receives the ID/password challenge;
- a loopback redirect listener receives the four-byte init handshake;
- a connection from a non-whitelisted address is rejected;
- `reloadsecurity` swaps the allowlist without a restart, and an invalid
  document leaves the previous list active.

Run it through CTest:

```powershell
ctest --preset windows-x64-debug -R dbsrv-loopback --output-on-failure
```

Or directly:

```powershell
pwsh -NoProfile -File tests/integration/dbsrv_loopback.ps1 `
  -ExeDir build/windows-x64-debug/Debug `
  -CommonDir build/Common
```

# TMSrv operations (headless)

TMSrv is a console application. It opens no window and needs no desktop
session on Windows or on Linux. The game listener port is unchanged (`8281`),
the DB link connects to `7514` and the optional billing link uses
`[tmsrv.billing]`. On Linux the binary is `tmsrv`; the Windows name is
`tmsrv.exe`.

## Runtime tree

TMSrv uses the same runtime root as DBSrv: it resolves it (`--root`, then
`W2PP_ROOT`, then the parent of the executable's directory) and changes its
working directory there.

```
<root>/
  bin/tmsrv             # tmsrv.exe on Windows
  settings.toml         # operator-owned (template: settings.sample.toml)
  tmsrv.runtime.toml    # server-owned overrides; created on first change
  logs/                 # tmsrv-server|chat|item-YYYYMMDD.log
  data/                 # content root
    manifest.toml       # generated by content-pack migrate
    maps.toml           # heightmap and attribute sidecar hashes
    maps/
      heightmap.dat     # 4096 x 4096 height grid
      attributemap.dat  # 1024 x 1024 attribute grid
    effects.toml
    rates.toml
    guilds.toml
    init_items.toml
    level_items.toml
    castle_quests.toml
    items.toml
    skills.toml
    messages.toml
    mob_names.toml
    mobs.toml           # npc and boss archetypes
    summons.toml        # slots 0-49
    spawns.toml         # generator indices, segments and references
    merchants.toml      # slots 0-127, generators, timers and stock
    client.toml         # client artifact salts
```

The legacy `ItemEffect.h`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt`,
`itemlist.csv`, `extraitem.csv`, `SkillData.csv`, `Language.txt`, `MobName.txt`,
`NPCGener.txt`, the `npc/`, `Boss/`, `boss/`, `BaseSummon/` and `BaseMob/`
directories and `Settings/{SancRate,QuestsRate,CompRate,CastleQuest,MobMerc}.txt`
are not read at runtime. They are only inputs to `content-pack migrate` and
remain available for rollback to the previous binary.

TMSrv no longer reads `heightmap.dat` or `AttributeMap.dat`; both grids come
from the verified `maps` pack. A missing or corrupted map sidecar is fatal at
startup. Keep the legacy files only for rollback to the previous binary.

TMSrv does not read or write `DBSRV/Run/Admin.txt` and does not read
`DBSRV/Run/Mac.txt`. DBSrv's admin allowlist moved to `settings.toml`
(`[dbsrv] admin_ips`) and the MAC block list moved to
`settings.toml` (see `tmsrv.security.mac_block` below). Neither server reads
an `Admin.txt` or `Mac.txt` at runtime.

TMSrv also never reads or writes `GuildInfo`, `Guild_<group>_<server>.txt`,
`Chall_<group>_<server>.txt`, `Trans.txt` or `GuildChamp_<group>_<server>.txt`.
Guild counters, castle ownership, taxes, challenge bids, fame, relations and
runtime names arrive from DBSrv. A runtime name is a database override: the
`guilds.toml` name is the default, and `readguildname` or the 03:00 refresh
reapplies the pack and then the overrides.

`settings.toml` is required: a missing or invalid document, a missing
`[tmsrv]`/`local_ip`, an address that is not in `[server_list]`, a listener
that cannot bind and a DB link that fails both startup attempts each log a
diagnostic to standard error and exit non-zero. Billing is optional; when
`[tmsrv.billing] enabled = false` (the default) no billing connection is
attempted.

| Key | Meaning |
| --- | --- |
| `tmsrv.local_ip` | Address the game listener binds; matched against `[server_list]` game-server entries to derive the group and server index. |
| `tmsrv.billing.enabled` / `host` / `port` | Optional billing target. |
| `tmsrv.game.*` | Every gameplay rule formerly read from `gameconfig.txt`, with the legacy defaults (template: `settings.sample.toml`). |
| `tmsrv.security.mac_block` | Optional MAC block list. Each entry has exactly four decimal octets in `0..255` (`address = [1, 2, 3, 4]`); at most 200 entries. A matching client is rejected after the account check. An invalid entry or an over-limit list fails startup with a diagnostic. |
| (runtime) | Admin-tunable gameplay values are persisted to `tmsrv.runtime.toml` and overlaid on `[tmsrv.game]` at boot. |

Convert a legacy `DBSRV/Run/Mac.txt` before removing the file:

```text
0 1.2.3.4
```

becomes

```toml
[[tmsrv.security.mac_block]]
address = [1, 2, 3, 4]
```

The old file's leading index is not used: entries are applied in document
order. A row of four zeroes is skipped, so the sample entry blocks nothing.

## Starting

```powershell
Set-Location <exe dir>
.\tmsrv.exe
```

`tmsrv --version` prints the installed version without reading configuration,
content or connecting to the database.

```bash
cd <exe dir>
./tmsrv
```

Startup order is preserved from the former `WinMain`: configuration, content
load and apply (mobs, summons, spawns, merchants, rates, level items and castle
quests), `Reboot`, local address/server group selection, DB link, billing link,
guild snapshot and the game listener. The DB connect is asynchronous: the first attempt
runs immediately, the second one 200 ms later when the first fails, and the
event loop keeps running between them. If both fail the process performs a
graceful shutdown and exits non-zero during boot. Guild actions remain disabled
until `_MSG_GuildStateReady` arrives; if the snapshot is rejected or the link
drops before it, TMSrv discards the staged rows and keeps the gate closed.

## Console commands

The console thread is started only when stdin is a terminal. Set
`W2PP_FORCE_CONSOLE=1` on Windows or Linux to feed commands through a pipe or
FIFO.

| Command | Action |
|---|---|
| `saveall` | Saves every online character (former menu action). |
| `reboot` | Starts the legacy `ServerDown` countdown. |
| `reloadguildstate` | Drops guild readiness and requests a fresh snapshot from DBSrv. Guild actions are refused until the new snapshot is applied. |
| `readguildname` | Rebuilds the guild name tables from the guilds pack and reapplies database name overrides; a failed reload keeps the previous names. |
| `readgameconfig` | Re-reads `settings.toml` and refreshes the status snapshot (runtime overrides apply at boot only). |
| `reloadsecurity` | Re-reads and validates `settings.toml`, then replaces only the MAC block list. A failed reload logs the diagnostic and keeps the previous list; gameplay values are unchanged and no file is written. |
| `reloadmob` | Reloads the spawns pack and replaces the generator table for subsequent spawns; live mobs keep their copies, and a failed reload keeps the previous generators. |
| `reloadmobmerchant` | Reloads the merchants pack, resets stock from the pack and replaces the merchant table; a failed reload keeps the previous merchants. |
| `status` | Prints the group/index/local address, user count, billing and server-down state plus the game configuration. |
| `quit` | Graceful shutdown. |

Commands are posted to the event loop, so they execute in submission order and
never interleave with a timer tick.

## Shutdown and exit codes

`quit`, `Ctrl+C`, `SIGINT` and `SIGTERM` share one path: stop the listener,
stop the reconnect ladder, send the billing logout record, close the
client/DB/billing links, flush and close the log files, then
exit with status `0`. A boot failure (missing/invalid `settings.toml`, an
address not in `[server_list]`, listener bind failure, both DB connect attempts
failed) logs a diagnostic and exits non-zero. Admin-tunable gameplay changes
are persisted to `tmsrv.runtime.toml` when they happen; `settings.toml` is never
rewritten. A requested `reboot` instead runs the legacy countdown and
shuts down through the second-tick handler once every user has been saved.

## Loopback verification

`tests/integration/tmsrv_smoke.ps1` builds a minimal runtime tree, runs the
real executable and verifies:

- a missing `settings.toml` or a missing `tmsrv.local_ip` exits non-zero with a diagnostic;
- an address that is not in `[server_list]` exits non-zero with a diagnostic;
- the DB link connects to a stub listener and sends the four-byte init
  handshake;
- the game port accepts a loopback client with the init handshake;
- the `status`, `saveall` and `quit` console commands work and the process
  exits successfully.

Run it through CTest:

```powershell
ctest --preset windows-x64-debug -R tmsrv-smoke --output-on-failure
```

Or directly:

```powershell
pwsh -NoProfile -File tests/integration/tmsrv_smoke.ps1 `
  -ExeDir build/windows-x64-debug/Debug `
  -CommonDir build/Common
```

### POSIX smoke test

On Linux x86_64, `tests/integration/posix_smoke.sh` builds a
temporary runtime tree, migrating content from a throwaway copy of the legacy
fixture with generated map sidecars (see
`tests/fixtures/content/prepare_legacy_source.sh`). It runs `dbimport --empty`
to mark the database as an intentionally empty store, starts the real `dbsrv`
and `tmsrv`, verifies the `8281` listener accepts the init handshake, sends
`quit` through a console FIFO, then starts TMSrv twice more and shuts it down
with `SIGINT` and with `SIGTERM`. Every run must exit with status `0` and log
the startup banner and the accepted session, which proves both signals use the
same graceful handler as `quit`; every wait is timeout-bounded and the
temporary tree is removed on exit. DBSrv needs a database, so the script reads
the `W2PP_PG_*` variables and exits with CTest's skip code `77` when they are
not set. Run it through the Compose runner, or point it at a database
yourself:

```bash
tests/db/run_db_tests.sh -- \
  bash tests/integration/posix_smoke.sh \
    --exe-dir build/linux-x64-debug --source-dir .
```

`ctest --preset linux-x64-debug -R posix-smoke` reports the test as skipped
unless `W2PP_PG_*` is exported in the environment.

The static source check (`platform-dependency-check`) also runs on Linux and
rejects Win32 or MSVC-only headers/functions outside `Code/platform/`.

## Connection diagnostics

Every log line is flushed as it is written, so today's file under `<root>/logs/`
shows what the running process is doing. A client connection produces:

| Log line | Meaning |
|---|---|
| `sys,game listener <ip>:8281 db <ip>:7514` | Listener and DB endpoint chosen at startup. |
| `sys,accept slot=N ip=<ip>` | TCP connection reached the game listener. |
| `sys,login account=<name> client=<version> size=<n>` | A decoded `_MSG_AccountLogin` frame. |
| `err,login rejected account=... client=... server=...` | Build/version mismatch; the client is told to rerun. |
| `err,client link N: init code mismatch` | The peer did not send the `INITCODE` handshake. |
| `err,db link: ...` / `err,db read fail` | The TMSrv -> DBSrv link failed; the two-attempt ladder runs. |

If a client shows "connecting" and **no `sys,accept` line appears**, the TCP
connection never reached the process. The listener binds `tmsrv.local_ip`; a
`127.0.0.1` value only accepts connections from the same
machine, so a remote client needs the machine's LAN address there (and in
`[server_list]`). If `sys,accept` appears without a `sys,login` line, the
handshake or the client build is the next thing to check.

`tests/tools/login_probe.cpp` (target `login_probe`) plays one real
`_MSG_AccountLogin` against a running server and prints every reply, which
separates a TMSrv/DBSrv problem from a client problem:

```powershell
.\login_probe.exe 127.0.0.1 8281 ADMIN <password>
```

