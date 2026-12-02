# Spec Delta

## ADDED Requirements

### Requirement: Merchant catalog

The content pack SHALL define merchants by slot `0..127` with a mob name, a spawn generator index, renew and reborn seconds, and sparse item slots `0..63` with stock. Slots SHALL be unique, the generator index SHALL be unique and resolve to a spawns entry, names and item values SHALL fit the legacy fields, and seconds and stock SHALL be non-negative.

#### Scenario: Merchant applied at startup

- **GIVEN** a merchant with a name, generator 6500 and one stocked item
- **WHEN** TMSrv starts
- **THEN** the merchant table contains that row as active with the declared stock

#### Scenario: Generator index zero

- **GIVEN** a merchant whose generator index is `0`
- **WHEN** TMSrv starts
- **THEN** the merchant is active and is not treated as an unconfigured row

#### Scenario: Missing generator

- **GIVEN** a merchant naming a generator absent from the spawns pack
- **WHEN** TMSrv starts
- **THEN** startup fails and names the merchant slot and the missing generator

#### Scenario: Duplicate merchant slot

- **GIVEN** two merchants with the same slot
- **WHEN** TMSrv starts
- **THEN** startup fails and names the duplicated slot

#### Scenario: Duplicate generator

- **GIVEN** two merchants pointing at the same generator
- **WHEN** TMSrv starts
- **THEN** startup fails and names the generator

#### Scenario: Item slot or stock out of range

- **GIVEN** a merchant item outside `0..63` or with negative stock
- **WHEN** TMSrv starts
- **THEN** startup fails and reports the slot and accepted range

#### Scenario: Seconds are literal

- **GIVEN** a merchant with `renew_seconds = 86400`
- **WHEN** the server runs
- **THEN** the restock interval is one day, not two

### Requirement: Merchant runtime behavior

At runtime an active merchant SHALL be identified by its pack row, not by a zero generator index. Spawning a configured generator SHALL copy the merchant carry, the timer SHALL restock and reborn using the configured seconds, and a purchase SHALL check and decrement stock only for the matching active merchant.

#### Scenario: Carry copied on spawn

- **GIVEN** an active merchant for generator 6500
- **WHEN** generator 6500 creates a mob
- **THEN** the leader carries the merchant’s configured items

#### Scenario: Restock

- **GIVEN** an active merchant whose stock was reduced by a purchase
- **WHEN** the renew interval elapses
- **THEN** the stock returns to the configured maximum

#### Scenario: Reborn

- **GIVEN** an active merchant with a reborn interval
- **WHEN** the reborn interval elapses
- **THEN** the configured generator is spawned again

#### Scenario: Purchase checks stock

- **GIVEN** an active merchant with zero stock in the purchased slot
- **WHEN** a player buys that item
- **THEN** the purchase is refused as out of stock

#### Scenario: Inactive rows ignored

- **GIVEN** an unconfigured merchant row
- **WHEN** spawning, restocking or buying runs
- **THEN** the row is ignored and cannot produce a false out-of-stock result

## MODIFIED Requirements

### Requirement: Legacy content cutover

The servers SHALL NOT read `ItemEffect.h`, `SancRate.txt`, `QuestsRate.txt`, `CompRate.txt`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt`, `CastleQuest.txt`, `itemlist.csv`, `extraitem.csv`, `SkillData.csv`, `Language.txt`, `MobName.txt`, `NPCGener.txt`, `Settings/MobMerc.txt`, or the `npc/`, `Boss/`, `boss/`, `BaseSummon/` and `BaseMob/` directories at runtime, and SHALL NOT write the client artifacts at runtime. Content SHALL come only from the pack, and a runtime tree containing the legacy files but no pack SHALL fail to start.

#### Scenario: Pack-only tree

- **GIVEN** a runtime tree with the content pack and none of the legacy files or mob directories
- **WHEN** either server starts
- **THEN** it starts normally

#### Scenario: Legacy-only tree

- **GIVEN** a runtime tree with the legacy files but no pack
- **WHEN** either server starts
- **THEN** startup fails with a diagnostic naming the missing manifest

#### Scenario: Legacy files ignored

- **GIVEN** a pack and a legacy file with conflicting values
- **WHEN** either server starts
- **THEN** the pack value is used

#### Scenario: No runtime client artifacts

- **GIVEN** a server started from a valid pack
- **WHEN** it boots
- **THEN** it does not create or rewrite `ItemList.bin`, `SkillData.bin`, `ItemCSum.h` or `SkillCSum.h`

### Requirement: Fidelity converter

A migration operation SHALL convert a legacy content tree, including the item, extra-item, skill, message, mob-name, mob, summon, base-mob, spawn and merchant files and directories, into the pack while reading but never modifying the source. It SHALL report every record as mapped, defaulted or rejected, SHALL report extra-item overrides and `Boss`/`boss` collisions explicitly, SHALL fail when any record is rejected, SHALL refuse to overwrite an existing pack, and SHALL produce deterministic output. A verification operation SHALL compare the effective data produced from the legacy readers with the data produced from the pack and SHALL report the first mismatch.

#### Scenario: Migration succeeds

- **GIVEN** a legacy content tree with valid records
- **WHEN** the migration runs
- **THEN** it writes the manifest and packs, reports every record as mapped, and the verification finds no mismatch

#### Scenario: Extra item override reported

- **GIVEN** a base item and an extra item for the same index
- **WHEN** the migration runs
- **THEN** it reports the override and the pack contains the extra row

#### Scenario: Boss directory collision reported

- **GIVEN** a `Boss/Vinha` file and a `boss/Vinha` file with different contents
- **WHEN** the migration runs
- **THEN** it reports the collision, rejects the ambiguous record and exits non-zero

#### Scenario: Mob field mismatch reported

- **GIVEN** a migrated mob whose applied equipment slot differs from the legacy record
- **WHEN** the verification runs
- **THEN** it reports the mob key, namespace and field

#### Scenario: Merchant item line parsed

- **GIVEN** a legacy line `Item_0: 5338 0 0 0 0 0 0 - 5`
- **WHEN** the migration runs
- **THEN** the pack stores item index 5338, three effect pairs and stock 5

#### Scenario: Merchant before first section

- **GIVEN** a merchant data line before the first `#` section
- **WHEN** the migration runs
- **THEN** it rejects the record and exits non-zero

#### Scenario: Legacy mob layout variants

- **GIVEN** a legacy tree whose `npc/` files are 816-byte, 756-byte or 920-byte `STRUCT_MOB` records
- **WHEN** the migration runs
- **THEN** every record is mapped using its layout and no record is rejected

#### Scenario: Stale mob data is defaulted

- **GIVEN** a mob with an equipment or carry index outside the item table or a negative experience, and a spawn whose leader is written `Cap.Explor.`
- **WHEN** the migration runs
- **THEN** it reports the stale data as defaulted and the spawn references the exact pack key `Cap.Explor`

#### Scenario: Migration rejects a record

- **GIVEN** a legacy record outside its accepted range or with an unknown effect name
- **WHEN** the migration runs
- **THEN** it reports the file, record and value, exits non-zero and does not claim success

#### Scenario: Re-run refuses to overwrite

- **GIVEN** a tree already migrated
- **WHEN** the migration runs again
- **THEN** it reports the existing pack rather than overwriting operator edits

#### Scenario: Deterministic output

- **GIVEN** the same legacy input converted twice
- **WHEN** both outputs are compared
- **THEN** they are byte-identical

### Requirement: Reload contract

Packs that are safe to change while players are online SHALL be reloadable at runtime, and boot-only packs SHALL reject a reload request with a diagnostic. A failed reload SHALL leave the previously applied data intact.

#### Scenario: Guild names reload

- **GIVEN** a running TMSrv whose guild names pack changed on disk
- **WHEN** the reload command runs
- **THEN** the new guild names are visible without restarting

#### Scenario: Spawns reload

- **GIVEN** a running TMSrv whose spawn pack changed on disk
- **WHEN** `reloadmob` runs
- **THEN** the new generators are used for subsequent spawns and existing live mobs keep their copies

#### Scenario: Merchants reload

- **GIVEN** a running TMSrv whose merchants pack changed on disk
- **WHEN** `reloadmobmerchant` runs
- **THEN** the new merchant table is active and stock is reset from the pack

#### Scenario: Base mobs reload

- **GIVEN** a running DBSrv whose base-mob pack changed on disk
- **WHEN** `readmobbase` runs
- **THEN** the new base records are used for subsequent character creation

#### Scenario: Boot-only pack reload

- **GIVEN** a running server
- **WHEN** a reload is requested for the mobs or summons pack
- **THEN** the request is rejected with a diagnostic and the current data remains in use

#### Scenario: Failed reload keeps old data

- **GIVEN** a running server with valid spawn or merchant data
- **WHEN** a reload reads an invalid pack
- **THEN** the reload fails and the previous generators or merchants remain in use
