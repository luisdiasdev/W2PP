# Proposal

## Why

After the content-pack migration, several legacy file readers and writers have no callers but still compile, advertise file paths and create dead surface area:

- `BASE_ReadSkillBin`, `BASE_ReadItemList`, `BASE_WriteMessageBin`, `BASE_ReadMessageBin`, `BASE_InitializeEffectName`, `BASE_WriteInitItem`, `BASE_ReadInitItem`, `BASE_InitializeInitItem` and `BASE_GetHttpRequest`.
- `CNPCGenerator::ReadRegion`, `DropList`, `LevelList`, `MAPREGION`, `pRegion`, `NumRegion` and `Offset`.
- Production debug dumps `TesteDie.txt`, `AttackDieTeste.txt` and `Gethalf.txt`.
- `WriteHeader` and `file_exists`, both uncalled.

These are the remaining dead references to legacy standalone files. They should be removed after `content-pack build --client` covers `UI/strdef.bin` and `InitItem.bin` (the separate client-artifact change).

## What Changes

- Remove the uncalled `Basedef` loaders/writers and their declarations. Keep `BASE_GetSum`/`BASE_GetSum2` where the client artifact generator still uses them.
- Remove the dormant NPC region/drop/level export code and the dead `MAPREGION`/`pRegion`/`NumRegion`/`Offset` fields.
- Remove the three production debug dumps and `WriteHeader`/`file_exists`.
- Remove the now-unused includes and declarations.
- Add a regression guard that the server sources contain no references to the removed legacy file paths.

Out of scope: `heightmap.dat`/`AttributeMap.dat` (map-pack change), DBSrv import/export paths (file-drop bridge change), and the active `BASE_InitializeAttribute` behavior.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `content/content-pack`: records that the legacy loaders are no longer compiled or called.

## Impact

- Changed: `Code/Basedef.{h,cpp}`, `Code/TMSrv/CNPCGene.{h,cpp}`, `Code/TMSrv/Server.{h,cpp}`, `Code/TMSrv/MobKilled.cpp`, `Code/TMSrv/ProcessSecMinTimer.cpp`, `Code/DBSrv/Server.{h,cpp}`, tests if they referenced removed helpers.
- No behavior change for active content paths.
- Depends on `add-message-and-inititem-client-artifacts` for the message/init-item `.bin` readers.
