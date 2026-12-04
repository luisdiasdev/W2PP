# Tasks

## 1. Map pack model and loader

- [x] 1.1 Add `PackId::Maps`, `has_maps` and `MapData` to `Code/content/Types.h`.
- [x] 1.2 Parse `maps.toml` in `Code/content/Packs.cpp`: heightmap/attribute file, exact size and SHA-256; reject absolute or escaping paths.
- [x] 1.3 Read the sidecars relative to the pack root, verify size and hash, and store the bytes in the snapshot; report pack/file/expected size on failure.
- [x] 1.4 Add `Maps` to the manifest order and to TMSrv's required set only; verify DBSrv loads without the sidecars.

## 2. Runtime apply

- [x] 2.1 Add `ApplyMaps` to `Code/TMSrv/ContentApply.cpp`, copying the heightmap into `pHeightGrid` and the attribute bytes into `g_pAttribute`.
- [x] 2.2 Call the map apply before `Reboot()` and remove the `heightmap.dat` read from `Reboot`.
- [x] 2.3 Remove the `AttributeMap.dat` reads and fallback from `BASE_InitializeAttribute`/`BASE_InitializeBaseDef`; keep `BASE_ApplyAttribute` behavior.
- [x] 2.4 Verify a missing/invalid map pack fails startup with a diagnostic, not a zero grid.

## 3. Migration and verification

- [x] 3.1 Add map conversion to `content-pack migrate`: locate the legacy files, copy them under `Common/content/maps/`, compute size/SHA-256 and write `maps.toml`.
- [x] 3.2 Add the manifest entry and deterministic ordering; refuse to overwrite an existing map pack without explicit replacement.
- [x] 3.3 Extend `content-pack verify`/`lint` and TMSrv `--check-content` to validate the sidecars and report missing/resized/corrupted files.
- [x] 3.4 Report which legacy candidate was used and reject conflicting `heightmap.dat`/`AttributeMap.dat` copies.

## 4. Tests and documentation

- [x] 4.1 Add tests for a valid map pack, missing sidecar, wrong size, hash mismatch and absolute path rejection.
- [x] 4.2 Add an apply test that checks the height/attribute grids match the sidecar bytes.
- [x] 4.3 Add a migration/verify test on a fixture tree with both legacy files.
- [x] 4.4 Update `docs/operations.md` with the map pack layout, migration command and removal of `heightmap.dat`/`AttributeMap.dat` from the TMSrv runtime tree.
- [x] 4.5 Run both preset builds, content tests, `content-pack migrate`/`verify` and a TMSrv startup against the migrated pack.

## Workflow follow-up

- Archive after review.
- Keep the dead-loader cleanup separate; it can remove the old map file helpers once this change is in.
