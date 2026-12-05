# Spec Delta

## MODIFIED Requirements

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
