# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

### Requirement: Legacy content cutover

The servers SHALL NOT read `ItemEffect.h`, `SancRate.txt`, `QuestsRate.txt`, `CompRate.txt`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt`, `CastleQuest.txt`, `itemlist.csv`, `extraitem.csv`, `SkillData.csv`, `Language.txt`, `MobName.txt`, `NPCGener.txt`, or the `npc/`, `Boss/`, `boss/`, `BaseSummon/` and `BaseMob/` directories at runtime, and SHALL NOT write the client artifacts at runtime. Content SHALL come only from the pack, and a runtime tree containing the legacy files but no pack SHALL fail to start.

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

A migration operation SHALL convert a legacy content tree, including the item, extra-item, skill, message, mob-name, mob, summon, base-mob and spawn files and directories, into the pack while reading but never modifying the source. It SHALL report every record as mapped, defaulted or rejected, SHALL report extra-item overrides and `Boss`/`boss` collisions explicitly, SHALL fail when any record is rejected, SHALL refuse to overwrite an existing pack, and SHALL produce deterministic output. A verification operation SHALL compare the effective data produced from the legacy readers with the data produced from the pack and SHALL report the first mismatch.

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

#### Scenario: Base mobs reload

- **GIVEN** a running DBSrv whose base-mob pack changed on disk
- **WHEN** `readmobbase` runs
- **THEN** the new base records are used for subsequent character creation

#### Scenario: Boot-only pack reload

- **GIVEN** a running server
- **WHEN** a reload is requested for the mobs or summons pack
- **THEN** the request is rejected with a diagnostic and the current data remains in use

#### Scenario: Failed reload keeps old data

- **GIVEN** a running server with valid spawn data
- **WHEN** a reload reads an invalid spawn pack
- **THEN** the reload fails and the previous generators remain in use
