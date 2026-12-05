# content/content-pack Specification

## Purpose

Replaces the ad-hoc content readers with a versioned, validated content pack: one manifest, typed tables, explicit diagnostics, a fidelity converter and a check mode, so content changes are reviewable and a bad record cannot silently leave the server on stale defaults.

## Requirements

### Requirement: Versioned content manifest

Both servers SHALL load a content manifest from the location configured in the settings document. The manifest SHALL declare a content version, the packs required by the process, and for each pack its file, record count and integrity hash. A missing, unreadable or unsupported manifest SHALL be a startup failure, and a required pack SHALL NOT be absent.

#### Scenario: Manifest selects the packs

- **GIVEN** a valid manifest declaring the packs required by the process
- **WHEN** either server starts
- **THEN** it loads exactly those packs and reports the content version

#### Scenario: Missing manifest

- **WHEN** a server starts with no content manifest at the configured location
- **THEN** startup fails with a non-zero exit code and a diagnostic naming the path

#### Scenario: Unsupported content version

- **GIVEN** a manifest whose content version is newer than the binary supports
- **WHEN** either server starts
- **THEN** startup fails and instructs the operator to upgrade the binary

#### Scenario: Integrity mismatch

- **GIVEN** hash verification is enabled and a pack file does not match its manifest hash
- **WHEN** either server starts
- **THEN** startup fails and names the pack, the expected hash and the actual hash

#### Scenario: Required pack absent

- **GIVEN** a manifest for TMSrv that omits a pack TMSrv requires
- **WHEN** TMSrv starts
- **THEN** startup fails and names the missing pack

### Requirement: Typed pack validation with actionable diagnostics

Each pack SHALL be a typed table with a stable key per record. The loader SHALL reject unknown records, unknown fields, duplicate keys, missing required fields and out-of-range values, and SHALL report the pack file, record key, field and accepted range for the first failure. A rejected pack SHALL prevent startup and SHALL NOT partially apply.

#### Scenario: Unknown field

- **GIVEN** an effects record containing a misspelled field
- **WHEN** a server starts
- **THEN** startup fails and the diagnostic names the pack, record and field

#### Scenario: Duplicate record key

- **GIVEN** two guild records with the same group, server and guild
- **WHEN** a server starts
- **THEN** startup fails and names the duplicated key

#### Scenario: Out-of-range value

- **GIVEN** a rate value outside its accepted range
- **WHEN** a server starts
- **THEN** startup fails and reports the accepted range

#### Scenario: No partial application

- **GIVEN** a valid effects pack followed by an invalid rates pack
- **WHEN** TMSrv starts
- **THEN** startup fails before any gameplay table is used

### Requirement: Effects catalog

The content pack SHALL define the static effect identifiers and names. Identifiers SHALL be unique and within the supported effect range, names SHALL be unique and non-empty, and the applied table SHALL contain exactly the declared entries.

#### Scenario: Effects applied

- **GIVEN** an effects pack with distinct identifiers and names
- **WHEN** a server starts
- **THEN** every declared name resolves to its declared identifier

#### Scenario: Duplicate identifier

- **GIVEN** two effects records sharing an identifier
- **WHEN** a server starts
- **THEN** startup fails and names the identifier

#### Scenario: Identifier outside the supported range

- **GIVEN** an effect identifier beyond the supported maximum
- **WHEN** a server starts
- **THEN** startup fails and reports the accepted range

### Requirement: Sanctification, quest and composition rates

The content pack SHALL provide the sanctification tables, the quest reward and level windows, and the composition rates. Each value SHALL be bounded to the range the legacy reader enforced, the applied values SHALL match the semantic field rather than the legacy keyword order, and a missing rates pack SHALL be fatal instead of retaining compiled defaults.

#### Scenario: Custom rates take effect

- **GIVEN** a rates pack with a non-default quest coin and a non-default composition chance
- **WHEN** TMSrv starts
- **THEN** the applied quest and composition values match the pack

#### Scenario: Legacy keyword collision

- **GIVEN** the legacy sanctification file addresses the mage table through the duplicate keyword
- **WHEN** the migration runs
- **THEN** the generated pack stores the mage table once and the effective values match the legacy last-writer result

#### Scenario: Missing rates pack

- **WHEN** TMSrv starts with a manifest that omits the rates pack
- **THEN** startup fails instead of using compiled defaults

### Requirement: Guild names

The content pack SHALL define guild names sparsely by group, server and guild identifier, with one to four name fields per row. Group, server and guild values SHALL be bounded to the supported ranges, the client-facing name length limit SHALL be enforced, duplicate keys SHALL be rejected, and both the server and client guild-name tables SHALL be populated consistently.

#### Scenario: Both tables populated

- **GIVEN** a guild record with four names
- **WHEN** a server starts
- **THEN** the server-side name and the client-facing four names resolve to the same record

#### Scenario: Duplicate guild key

- **GIVEN** two records for the same group, server and guild
- **WHEN** a server starts
- **THEN** startup fails and names the key

#### Scenario: Client name too long

- **GIVEN** a client-facing guild name longer than the supported limit
- **WHEN** a server starts
- **THEN** startup fails and reports the limit

### Requirement: Initial items, level items and castle quests

The content pack SHALL provide the initial ground items, the level-up item table and the castle quest table. Positions, item indices, class/build selectors, level bounds, quest count and prize slots SHALL be validated, and the applied tables SHALL preserve the legacy expansion rules, including the all-class and all-build selectors.

#### Scenario: Level item expansion

- **GIVEN** a level item with the all-class and all-build selectors
- **WHEN** TMSrv starts
- **THEN** every class and build cell for that level resolves to the declared item

#### Scenario: Castle prize

- **GIVEN** a castle quest with a prize in a specific slot
- **WHEN** TMSrv starts
- **THEN** that slot holds the declared item and effects and other slots remain empty

#### Scenario: Item index out of range

- **GIVEN** an initial item or level item referencing an index beyond the item ceiling
- **WHEN** TMSrv starts
- **THEN** startup fails and reports the record and accepted range

### Requirement: Item catalog

The content pack SHALL define the item catalog by index, including name, mesh and texture, requirements, up to twelve static effects, price, unique, position, extra and grade. Indices SHALL be unique and within the item ceiling, names SHALL be non-empty and within the legacy field width, and every effect identifier SHALL resolve to an entry in the effects pack. Initial, level and castle item references SHALL resolve to an item row.

#### Scenario: Item applied

- **GIVEN** an item record with a name, requirements and three effects
- **WHEN** a server starts
- **THEN** the item table entry at that index holds the declared name, requirements, effects and pricing fields

#### Scenario: Unknown effect identifier

- **GIVEN** an item record referencing an effect identifier absent from the effects pack
- **WHEN** a server starts
- **THEN** startup fails and names the item index and the unknown effect

#### Scenario: Duplicate item index

- **GIVEN** two item records with the same index
- **WHEN** a server starts
- **THEN** startup fails and names the duplicated index

#### Scenario: Extra item override

- **GIVEN** an item index present in both the base and extra legacy item files
- **WHEN** the migration runs
- **THEN** the extra row wins, the override is reported, and the pack contains one row for that index

#### Scenario: Unresolved item reference

- **GIVEN** an initial item, level item or castle prize referencing an item index absent from the item pack
- **WHEN** a server starts
- **THEN** startup fails and names the referencing record and the missing item

#### Scenario: Item name too long

- **GIVEN** an item name longer than the legacy field width
- **WHEN** a server starts
- **THEN** startup fails and reports the limit

### Requirement: Skill catalog

The content pack SHALL define skills by index with the effective spell fields: skill point, target type, mana, delay, range, instance, tick, affect, action array, attributes, aggression, target count, party flag, resist and passive. Indices SHALL be unique and within the skill ceiling, the action array SHALL have exactly six byte values, and the applied values SHALL match the effective legacy values.

#### Scenario: Skill applied

- **GIVEN** a skill record with a mana cost, range and action array
- **WHEN** a server starts
- **THEN** the skill table entry holds the declared values

#### Scenario: Duplicate skill index

- **GIVEN** two skill records with the same index
- **WHEN** a server starts
- **THEN** startup fails and names the duplicated index

#### Scenario: Invalid action array

- **GIVEN** a skill record whose action array does not have six values
- **WHEN** a server starts
- **THEN** startup fails and reports the expected length

#### Scenario: Effective affect time

- **GIVEN** a legacy skill whose affect time is divided during loading
- **WHEN** the migration runs
- **THEN** the pack stores the effective value and the verifier matches the legacy table

### Requirement: Localized text tables

The content pack SHALL define the message table by identifier and the mob-name table by identifier. Message identifiers SHALL be within the legacy message range and message text SHALL fit the legacy field; mob-name identifiers SHALL be within the legacy range and both name fields SHALL fit the legacy width. Duplicate identifiers SHALL be rejected and omitted identifiers SHALL remain empty.

#### Scenario: Message applied

- **GIVEN** a message record with a valid identifier and text
- **WHEN** TMSrv starts
- **THEN** the message table entry holds the declared text

#### Scenario: Duplicate message identifier

- **GIVEN** two message records with the same identifier
- **WHEN** TMSrv starts
- **THEN** startup fails and names the identifier

#### Scenario: Mob name applied

- **GIVEN** a mob-name record with a name and a display value
- **WHEN** TMSrv starts
- **THEN** both name slots resolve to the declared values

#### Scenario: Text too long

- **GIVEN** a message or mob name longer than its legacy field
- **WHEN** TMSrv starts
- **THEN** startup fails and reports the field limit

### Requirement: Mob archetype catalog

The content pack SHALL define mob archetypes by namespace (`npc` or `boss`) and name, including the score fields (applied to both base and current score), scalar fields, up to sixteen equipment slots and up to sixty-four carry slots. Names SHALL be unique within a namespace, slots SHALL be sparse and in range, and applying a record SHALL reproduce the `STRUCT_MOB` values the legacy reader produced.

#### Scenario: Lookup by namespace and name

- **GIVEN** a mob record in the `npc` namespace and another in the `boss` namespace with the same name
- **WHEN** the server looks up one of them
- **THEN** it finds the record in the requested namespace without ambiguity

#### Scenario: Duplicate mob key

- **GIVEN** two records with the same namespace and name
- **WHEN** a server starts
- **THEN** startup fails and names the duplicated key

#### Scenario: Unknown namespace

- **GIVEN** a mob record with a namespace other than `npc` or `boss`
- **WHEN** a server starts
- **THEN** startup fails and reports the accepted namespaces

#### Scenario: Sparse equipment and carry

- **GIVEN** a mob record with equipment in slots 0 and 13 and carry in slots 5 and 40
- **WHEN** the pack is applied
- **THEN** those slots hold the declared items and every other slot is empty

#### Scenario: Mob name too long

- **GIVEN** a mob name longer than the legacy field
- **WHEN** a server starts
- **THEN** startup fails and reports the limit

### Requirement: Summon catalog

The content pack SHALL define summon slots `0..49` with an embedded mob record per slot. Slots SHALL be unique and in range, omitted slots SHALL remain zero, and applying the pack SHALL populate the summon table without reading `BaseSummon/`.

#### Scenario: Summon slot applied

- **GIVEN** a summon record in slot 12 with a complete mob record
- **WHEN** TMSrv starts
- **THEN** summon slot 12 holds the declared mob

#### Scenario: Duplicate summon slot

- **GIVEN** two summon records with the same slot
- **WHEN** TMSrv starts
- **THEN** startup fails and names the duplicated slot

#### Scenario: Sparse summon slots

- **GIVEN** a summon pack that defines slots 0–39 and omits 40–49
- **WHEN** TMSrv starts
- **THEN** slots 40–49 remain empty

#### Scenario: Summon slot out of range

- **GIVEN** a summon record outside `0..49`
- **WHEN** TMSrv starts
- **THEN** startup fails and reports the accepted range

### Requirement: Base mob catalog

The content pack SHALL define base mob classes `0..3` with an embedded mob record per class. All four classes SHALL be present, duplicate classes SHALL be rejected, and DBSrv SHALL populate the base set from the pack without reading `BaseMob/`.

#### Scenario: All base classes present

- **GIVEN** a base-mob pack with the four class records
- **WHEN** DBSrv starts
- **THEN** the base set holds the declared records for each class

#### Scenario: Missing base class

- **GIVEN** a base-mob pack without one of the four classes
- **WHEN** DBSrv starts
- **THEN** startup fails and names the missing class

#### Scenario: Duplicate base class

- **GIVEN** two base-mob records with the same class
- **WHEN** DBSrv starts
- **THEN** startup fails and names the duplicated class

### Requirement: Spawn generator catalog

The content pack SHALL define spawn generators by index `0..8191` with timing and group settings, leader and follower names resolved in the `npc` namespace, up to five segments and optional fight, flee and die actions. Indices SHALL be unique, applying SHALL preserve generator indices and `NumList`, and a missing mob reference SHALL be rejected.

#### Scenario: Leader and follower resolved

- **GIVEN** a spawn record whose leader and follower name existing `npc` mobs
- **WHEN** TMSrv starts
- **THEN** the generator holds full leader and follower records for those names

#### Scenario: Missing mob reference

- **GIVEN** a spawn record naming a mob absent from the `mobs` pack
- **WHEN** TMSrv starts
- **THEN** startup fails and names the spawn index and the missing mob

#### Scenario: Generator index preserved

- **GIVEN** a spawn record with index 397, where other generators leave gaps
- **WHEN** TMSrv starts
- **THEN** generator 397 holds the record and `NumList` covers the highest index

#### Scenario: Duplicate generator index

- **GIVEN** two spawn records with the same index
- **WHEN** TMSrv starts
- **THEN** startup fails and names the duplicated index

#### Scenario: Segment and action limits

- **GIVEN** a spawn record with a sixth segment or an action longer than the legacy field
- **WHEN** TMSrv starts
- **THEN** startup fails and reports the limit

#### Scenario: Optional action lines

- **GIVEN** a migrated spawn record with no fight, flee or die actions
- **WHEN** TMSrv starts
- **THEN** the generator’s action arrays are empty and the mobs stay silent as before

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

### Requirement: Byte-preserving text encoding

Pack text SHALL be valid UTF-8 TOML in which each codepoint up to `U+00FF` represents one legacy byte. The loader SHALL reject a codepoint above `U+00FF`, and the serializer SHALL escape every byte outside printable ASCII as `\u00XX`, so a load-serialize-load cycle reproduces the original bytes exactly.

#### Scenario: Legacy byte round-trip

- **GIVEN** a legacy name containing CP949 or CP1252 bytes above `0x7F`
- **WHEN** the migration writes the pack and the server loads it
- **THEN** the applied name bytes are identical to the source bytes

#### Scenario: Character above the byte range

- **GIVEN** a pack string containing a codepoint above `U+00FF`
- **WHEN** a server starts
- **THEN** startup fails and names the record and field

#### Scenario: Serializer escapes non-ASCII bytes

- **GIVEN** a name containing bytes above `0x7F`
- **WHEN** the pack is serialized
- **THEN** each such byte is written as a `\u00XX` escape and the file remains valid UTF-8

#### Scenario: ASCII stays readable

- **GIVEN** a name containing only printable ASCII
- **WHEN** the pack is serialized
- **THEN** the name is written literally without escapes

### Requirement: Client artifact generation

`content-pack build --client` SHALL generate `ItemList.bin`, `SkillData.bin`, `ItemCSum.h`, `SkillCSum.h`, `UI/strdef.bin` and `InitItem.bin` from the pack into a requested output directory, reproducing the legacy file format and checksum for the fully applied item, skill, message and initial-item tables. The servers SHALL NOT write these artifacts at runtime.

#### Scenario: Artifacts generated

- **GIVEN** a valid pack with items, skills, messages and initial items
- **WHEN** the client build runs with an output directory
- **THEN** all six artifacts exist below that directory, with `strdef.bin` under `UI/`

#### Scenario: Format and checksum parity

- **GIVEN** a legacy content tree and its pack equivalent
- **WHEN** the client build runs
- **THEN** the item and skill artifacts have the legacy format, obfuscation and checksum values

#### Scenario: Client salt preserved

- **GIVEN** a legacy item or skill artifact carrying a salt and a migrated pack that records it
- **WHEN** the client build runs
- **THEN** the generated artifact carries the same salt

#### Scenario: Merged item view

- **GIVEN** an extra-item override for an index
- **WHEN** the client build runs
- **THEN** the item artifact contains the merged row, not the pre-override value

#### Scenario: Message artifact parity

- **GIVEN** a pack whose messages match a legacy `Language.txt`
- **WHEN** the client build runs
- **THEN** `UI/strdef.bin` is the `MAX_STRING * 128` byte table XOR `0x5A` followed by the legacy `BASE_GetSum` checksum

#### Scenario: Initial-item artifact parity

- **GIVEN** a pack whose initial items match a legacy `InitItem.csv`
- **WHEN** the client build runs
- **THEN** `InitItem.bin` is exactly `STRUCT_INITITEM * MAX_INITITEM` bytes XOR `0xFF` with no trailing salt

#### Scenario: Server writes no artifacts

- **GIVEN** a server started from a valid pack
- **WHEN** it boots and shuts down
- **THEN** it creates or rewrites no client artifact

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

- **GIVEN** a pack and a legacy file or mob directory with conflicting values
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

#### Scenario: Legacy mob layout variants

- **GIVEN** a legacy tree whose `npc/` files are 816-byte, 756-byte or 920-byte `STRUCT_MOB` records
- **WHEN** the migration runs
- **THEN** every record is mapped using its layout and no record is rejected

#### Scenario: Stale mob data is defaulted

- **GIVEN** a mob with an equipment or carry index outside the item table or a negative experience, and a spawn whose leader is written `Cap.Explor.`
- **WHEN** the migration runs
- **THEN** it reports the stale data as defaulted and the spawn references the exact pack key `Cap.Explor`

### Requirement: Validation without side effects

Both servers SHALL support a check mode that loads and validates the manifest and every required pack and exits without binding a listener, connecting to the database or writing any file.

#### Scenario: Valid pack

- **WHEN** the check mode runs against a valid pack
- **THEN** it exits successfully and writes no file

#### Scenario: Invalid pack

- **WHEN** the check mode runs against an invalid pack
- **THEN** it exits non-zero with the same diagnostic a normal startup would produce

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
- **WHEN** a reload reads an invalid spawn or merchant pack
- **THEN** the reload fails and the previous generators or merchants remain in use

### Requirement: Content version reporting

Both servers SHALL report the loaded content version and manifest path at startup and in the status snapshot, so operators can confirm that every server in a group uses the same content.

#### Scenario: Version in the log

- **WHEN** either server starts with a valid pack
- **THEN** a startup log line states the content version and manifest path

### Requirement: No dead legacy loader surface

The server binaries SHALL NOT compile or call the legacy file helpers that have no active content path, and the server sources SHALL NOT reference their legacy files. Active content paths and client artifact generation SHALL remain unchanged.

#### Scenario: Dead helpers are gone

- **GIVEN** the built TMSrv and DBSrv binaries
- **WHEN** the source and declaration surface is inspected
- **THEN** `BASE_ReadSkillBin`, `BASE_ReadItemList`, `BASE_WriteMessageBin`, `BASE_ReadMessageBin`, `BASE_InitializeEffectName`, `BASE_WriteInitItem`, `BASE_ReadInitItem`, `BASE_InitializeInitItem` and `BASE_GetHttpRequest` are absent

#### Scenario: No legacy file references

- **GIVEN** the server sources
- **WHEN** they are searched for `SkillData.bin`, `ItemList.bin`, `ExtraItem.bin`, `UI/strdef.bin` and `InitItem.bin`
- **THEN** only the client artifact generator and migration tools mention those names

#### Scenario: Active content still works

- **GIVEN** a valid content pack
- **WHEN** either server starts and runs its normal content paths
- **THEN** items, skills, messages, initial items, mobs and spawns behave as before

### Requirement: No dormant NPC export surface

The NPC generator SHALL NOT compile the dormant region/drop/level exports or their state. The active spawn table and generation path SHALL remain unchanged.

#### Scenario: Export methods are gone

- **GIVEN** the TMSrv source
- **WHEN** the NPC generator surface is inspected
- **THEN** `ReadRegion`, `DropList`, `LevelList`, `MAPREGION`, `pRegion`, `NumRegion`, `Offset` and the `Regions.txt`/`./Drop`/`./LevelList` references are absent

#### Scenario: Spawn generation still works

- **GIVEN** a valid spawn pack
- **WHEN** TMSrv generates a mob
- **THEN** the generator table, index, segment and leader behavior are unchanged

### Requirement: No production debug dumps

The servers SHALL NOT create the legacy combat debug files during normal operation.

#### Scenario: Debug dumps are gone

- **GIVEN** a combat/arena session that previously triggered the debug writers
- **WHEN** it runs
- **THEN** no `TesteDie.txt`, `AttackDieTeste.txt` or `Gethalf.txt` is created

### Requirement: Map pack

The content pack SHALL define a TMSrv-only `maps` pack that references a heightmap sidecar and an attribute-map sidecar under the pack root. Each sidecar SHALL declare its exact byte size and SHA-256. The loader SHALL verify both values before returning the pack, and TMSrv SHALL apply the verified bytes before `Reboot` uses the grids.

#### Scenario: Map pack loads

- **GIVEN** a `maps.toml` with a valid 16 MiB heightmap and 1 MiB attribute sidecar
- **WHEN** TMSrv loads the content
- **THEN** the height and attribute grids contain the sidecar bytes

#### Scenario: Missing sidecar

- **GIVEN** a `maps.toml` naming a file absent from the pack root
- **WHEN** the content loads
- **THEN** loading fails with a diagnostic naming the pack, file and expected size

#### Scenario: Wrong size

- **GIVEN** a heightmap sidecar whose size differs from the declared size
- **WHEN** the content loads
- **THEN** loading fails and reports the declared and actual sizes

#### Scenario: Hash mismatch

- **GIVEN** a sidecar whose bytes do not match the declared SHA-256
- **WHEN** the content loads
- **THEN** loading fails and names the pack and sidecar

#### Scenario: DBSrv ignores the map pack

- **GIVEN** a manifest containing the maps pack
- **WHEN** DBSrv loads content
- **THEN** it does not require or read the map sidecars

#### Scenario: Legacy map files are ignored

- **GIVEN** a valid map pack and legacy `heightmap.dat`/`AttributeMap.dat` files with conflicting bytes
- **WHEN** TMSrv starts
- **THEN** the pack bytes are used and neither legacy file is read

### Requirement: Map migration and verification

The migration operation SHALL copy the legacy `heightmap.dat` and `AttributeMap.dat` into the map pack, compute their sizes and SHA-256, and write `maps.toml` and the manifest entry. Verification SHALL fail on a missing, resized or corrupted sidecar.

#### Scenario: Migration copies the maps

- **GIVEN** a legacy tree containing `heightmap.dat` and `AttributeMap.dat`
- **WHEN** the migration runs
- **THEN** the sidecars exist under the pack root, `maps.toml` declares their hashes and the verification passes

#### Scenario: Re-run refuses to overwrite

- **GIVEN** a tree already migrated
- **WHEN** the migration runs again
- **THEN** it reports the existing map pack rather than overwriting operator edits

#### Scenario: Verification catches corruption

- **GIVEN** a migrated map pack whose heightmap was modified after generation
- **WHEN** verification runs
- **THEN** it reports the map pack and sidecar mismatch
