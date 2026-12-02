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

`content-pack build --client` SHALL generate `ItemList.bin`, `SkillData.bin`, `ItemCSum.h` and `SkillCSum.h` from the pack into a requested output directory, reproducing the legacy file format and checksum for the fully applied item and skill tables. The servers SHALL NOT write these artifacts at runtime.

#### Scenario: Artifacts generated

- **GIVEN** a valid pack with items and skills
- **WHEN** the client build runs with an output directory
- **THEN** the four artifacts exist in that directory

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

#### Scenario: Server writes no artifacts

- **GIVEN** a server started from a valid pack
- **WHEN** it boots and shuts down
- **THEN** it creates or rewrites no client artifact

### Requirement: Legacy content cutover

The servers SHALL NOT read `ItemEffect.h`, `SancRate.txt`, `QuestsRate.txt`, `CompRate.txt`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt`, `CastleQuest.txt`, `itemlist.csv`, `extraitem.csv`, `SkillData.csv`, `Language.txt` or `MobName.txt` at runtime, and SHALL NOT write the client artifacts at runtime. Content SHALL come only from the pack, and a runtime tree containing the legacy files but no pack SHALL fail to start.

#### Scenario: Pack-only tree

- **GIVEN** a runtime tree with the content pack and none of the legacy files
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

A migration operation SHALL convert a legacy content tree, including the item, extra-item, skill, message and mob-name files, into the pack while reading but never modifying the source. It SHALL report every record as mapped, defaulted or rejected, SHALL report extra-item overrides explicitly, SHALL fail when any record is rejected, SHALL refuse to overwrite an existing pack, and SHALL produce deterministic output. A verification operation SHALL compare the effective data produced from the legacy readers with the data produced from the pack and SHALL report the first mismatch.

#### Scenario: Migration succeeds

- **GIVEN** a legacy content tree with valid records
- **WHEN** the migration runs
- **THEN** it writes the manifest and packs, reports every record as mapped, and the verification finds no mismatch

#### Scenario: Extra item override reported

- **GIVEN** a base item and an extra item for the same index
- **WHEN** the migration runs
- **THEN** it reports the override and the pack contains the extra row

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

#### Scenario: Boot-only pack reload

- **GIVEN** a running server
- **WHEN** a reload is requested for the effects pack
- **THEN** the request is rejected with a diagnostic and the current effects remain in use

#### Scenario: Failed reload keeps old data

- **GIVEN** a running server with valid guild names
- **WHEN** a reload reads an invalid guild names pack
- **THEN** the reload fails and the previous guild names remain in use

### Requirement: Content version reporting

Both servers SHALL report the loaded content version and manifest path at startup and in the status snapshot, so operators can confirm that every server in a group uses the same content.

#### Scenario: Version in the log

- **WHEN** either server starts with a valid pack
- **THEN** a startup log line states the content version and manifest path
