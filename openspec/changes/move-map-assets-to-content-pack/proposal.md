# Proposal

## Why

After the guild and security changes, the only active game data that still comes from standalone files is the map data:

- `heightmap.dat` is read directly in `TMSrv/Server.cpp` (`Reboot`) into the 4096×4096 height grid.
- `AttributeMap.dat` is read by `BASE_InitializeAttribute` into the 1024×1024 collision mask, with a legacy fallback to `../../TMSRV/Run/AttributeMap.dat`.

Both are versioned world content but are absent from the manifest, unverified and outside the `content-pack` lifecycle. They are also large binaries (16 MiB and 1 MiB), so embedding them directly in TOML would be impractical.

## What Changes

- Add a `maps` content pack, required by TMSrv.
- `maps.toml` names two binary sidecars under the pack root and records their exact size and SHA-256:
  ```toml
  [heightmap]
  file = "maps/world.heightmap"
  size = 16777216
  sha256 = "..."

  [attribute_map]
  file = "maps/world.attribute"
  size = 1048576
  sha256 = "..."
  ```
- The loader reads and verifies the sidecars; a missing file, wrong size or hash mismatch fails the content load.
- `Snapshot` carries the decoded heightmap and attribute bytes; the TMSrv content apply copies them into `pHeightGrid`/`g_pAttribute` before `Reboot`.
- `Reboot` and `BASE_InitializeAttribute` stop opening `heightmap.dat`/`AttributeMap.dat`.
- `content-pack migrate` copies the legacy map files into the pack, hashes them and writes `maps.toml`; `content-pack verify` and `--check-content` validate the sidecars.
- TMSrv-only: DBSrv does not require or load the map pack.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `content/content-pack`: adds the map pack, sidecar verification and the runtime cutover from `heightmap.dat`/`AttributeMap.dat`.

## Impact

- New: `Code/content/MapData.*` (or equivalent), map records in `Code/content/Types.h`, parser/serializer entry in `Code/content/Packs.cpp`.
- Changed: `Code/content/Loader.cpp`, `Code/content/Convert.cpp`, `Code/TMSrv/ContentApply.cpp`, `Code/TMSrv/Server.cpp`, `Code/Basedef.cpp`, `Code/tools/content_pack.cpp`, `CMakeLists.txt`.
- Docs: map pack layout, migration and the removed runtime files.
- Operator impact: run `content-pack migrate` once to copy the two map files into `Common/content/maps/`; keep the old files for rollback.
