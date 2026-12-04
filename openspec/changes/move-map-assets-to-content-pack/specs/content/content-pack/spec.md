# Spec Delta

## ADDED Requirements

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
