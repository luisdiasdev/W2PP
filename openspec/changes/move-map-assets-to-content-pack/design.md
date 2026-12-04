# Design

## Context

`TMSrv/Server.cpp` reads `./heightmap.dat` into `pHeightGrid[4096][4096]` inside `Reboot`; a missing file only logs and leaves a zero grid. `BASE_InitializeAttribute` reads `./AttributeMap.dat`, falls back to `../../TMSRV/Run/AttributeMap.dat`, and reports a fatal error when both are missing.

The content loader already has a manifest, per-pack hashes, typed TOML parsing, a snapshot and a verify/lint path. The map files are the only active content inputs outside it.

## Goals / Non-Goals

**Goals:**

- Put both map assets under the pack lifecycle with hashes and sizes.
- Apply them before any TMSrv code uses the grids.
- Keep the runtime format unchanged (raw bytes).
- Make migration and verification deterministic.

**Non-Goals:**

- Re-encoding or compressing the map data.
- Supporting multiple worlds or per-zone maps; the current server has one global heightmap and attribute map.
- Changing `BASE_ApplyAttribute`, pathfinding or collision semantics.

## Decisions

### D1. Binary sidecars, not TOML arrays

The heightmap is 16 MiB and the attribute map 1 MiB. A base64 field would add 33% and make the pack multi-megabyte text. The pack therefore contains a small `maps.toml` plus two binary sidecars:

```
Common/content/
  maps.toml
  maps/world.heightmap
  maps/world.attribute
```

`maps.toml`:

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

The manifest hashes `maps.toml`; the TOML hashes the sidecars. This keeps the existing manifest format and gives the loader exact validation data.

### D2. New pack id and snapshot fields

Add `PackId::Maps`, `has_maps`, and a `MapData` value in `Snapshot`:

```cpp
struct MapSidecar
{
    std::string file;
    std::int32_t size = 0;
    std::string sha256;
    std::vector<unsigned char> bytes;
};

struct MapData
{
    MapSidecar heightmap;
    MapSidecar attribute_map;
};
```

The parser reads the sidecars relative to the directory holding `maps.toml`,
requires the legacy 16 MiB and 1 MiB grid sizes, checks the declared size,
computes SHA-256, and only then stores the bytes. Errors use the same
`Diagnostic` shape as other packs.

The pack is required for TMSrv and optional/ignored for DBSrv. The manifest may still list it for DBSrv; DBSrv simply does not include it in its required set.

### D3. Apply before Reboot

`ApplyTmsrvContent` copies `snapshot.maps.heightmap` into `pHeightGrid` and `snapshot.maps.attribute_map` into `g_pAttribute` before `Reboot()` runs. `Reboot` clears the mob and item grids but leaves the already-applied height grid in place; it no longer opens a file. `BASE_InitializeBaseDef` no longer calls the attribute file loader, and `BASE_InitializeAttribute` is removed.

A missing or invalid map pack is a startup failure, not a zeroed grid. This matches the existing `AttributeMap.dat` behavior and removes a silent map-corruption path.

### D4. Migration and verification

`content-pack migrate` looks for the legacy files in the same places the old loaders did (`<tree>/heightmap.dat`, `<tree>/AttributeMap.dat`, and the TMSrv Run fallbacks), copies them to `Common/content/maps/world.*`, computes size/SHA-256, and writes `maps.toml` plus the manifest entry. It reports mapped/defaulted/rejected records like the other converters.

`content-pack verify` and `--check-content` re-read the sidecars and compare size and hash. The migration refuses to overwrite an existing `maps.toml` unless the operator opts in.

### D5. Path resolution and portability

All sidecar paths are relative to the pack root and use forward slashes in the TOML. The loader resolves them through the existing `ResolvePath` helper; absolute paths are rejected so a pack cannot read outside its root.

## Risks / Trade-offs

- **Large files in the pack tree.** A 16 MiB sidecar is large for a source-controlled pack, but it is the same data the server already required and avoids a 21 MiB TOML string.
- **Manifest coverage.** The manifest hash covers `maps.toml`, not the sidecars directly; the sidecar hashes in the TOML close that gap. A future manifest extension could list sidecars explicitly.
- **Startup strictness.** A missing map pack now fails TMSrv rather than running with a zero grid. This is intentional: a zero grid changes collision and pathfinding globally.
- **Migration source ambiguity.** The legacy tree may contain `heightmap.dat` in several places; the importer reports which candidate it used and rejects multiple conflicting copies.

## Migration Plan

1. Add `PackId::Maps`, `MapData`, the parser and sidecar verification.
2. Apply the map bytes before `Reboot` and remove the runtime file reads.
3. Extend `content-pack migrate`/`verify`/`--check-content`.
4. Migrate the operator tree, run `--check-content`, then start TMSrv.
5. Rollback is the previous binary plus the untouched legacy files; the map pack is additive.

## Impact

- `Code/content/Types.h`, `Packs.cpp`, `Loader.cpp`, `Convert.cpp`, `Code/TMSrv/ContentApply.cpp`, `Code/TMSrv/Server.cpp`, `Code/Basedef.cpp`, `Code/tools/content_pack.cpp`, `CMakeLists.txt`.
- Tests for parse/verify/apply/migration and the removed runtime reads.
- `docs/operations.md` runtime tree and migration instructions.
