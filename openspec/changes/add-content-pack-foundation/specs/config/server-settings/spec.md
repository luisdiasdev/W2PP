# Spec Delta

## ADDED Requirements

### Requirement: Content pack location

The settings document SHALL provide the content root, the manifest path relative to that root and whether pack integrity hashes are verified. Paths SHALL resolve relative to the executable directory. A missing manifest, an unreadable path or a missing `[content]` section for a process that requires content SHALL be a startup failure with a diagnostic.

#### Scenario: Default content location

- **GIVEN** a settings document with no `[content]` overrides
- **WHEN** a server that requires content starts
- **THEN** it loads the manifest from the documented default root and path

#### Scenario: Operator override

- **GIVEN** a settings document naming a different content root and manifest
- **WHEN** a server starts
- **THEN** it loads the manifest from that location

#### Scenario: Missing manifest

- **GIVEN** a settings document whose content root contains no manifest
- **WHEN** either server starts
- **THEN** startup fails with a diagnostic naming the resolved manifest path

#### Scenario: Hash verification enabled

- **GIVEN** a settings document with hash verification enabled
- **WHEN** a pack file does not match its manifest hash
- **THEN** startup fails and names the pack and the mismatch

#### Scenario: Importer ignores content

- **GIVEN** the importer loading the same settings document
- **WHEN** the content section is absent or points at no pack
- **THEN** the importer still starts, because it does not consume content
