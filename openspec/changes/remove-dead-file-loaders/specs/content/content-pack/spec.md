# Spec Delta

## ADDED Requirements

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
