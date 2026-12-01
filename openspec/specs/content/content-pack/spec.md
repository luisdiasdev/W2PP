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

### Requirement: Legacy content cutover

The servers SHALL NOT read `ItemEffect.h`, `SancRate.txt`, `QuestsRate.txt`, `CompRate.txt`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt` or `CastleQuest.txt` at runtime. Content SHALL come only from the pack, and a runtime tree containing the legacy files but no pack SHALL fail to start.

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

### Requirement: Fidelity converter

A migration operation SHALL convert a legacy content tree into the pack, reading but never modifying the source. It SHALL report every record as mapped, defaulted or rejected, SHALL fail when any record is rejected, SHALL refuse to overwrite an existing pack, and SHALL produce deterministic output. A verification operation SHALL compare the effective data produced from the legacy readers with the data produced from the pack and SHALL report the first mismatch.

#### Scenario: Migration succeeds

- **GIVEN** a legacy content tree with valid records
- **WHEN** the migration runs
- **THEN** it writes the manifest and packs, reports every record as mapped, and the verification finds no mismatch

#### Scenario: Migration rejects a record

- **GIVEN** a legacy record outside its accepted range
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
