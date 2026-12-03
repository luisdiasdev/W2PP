# Design

## Context

The content migration left the old loaders in place because they shared declarations and helper code. A call-site audit now shows:

- `BASE_ReadSkillBin`, `BASE_ReadItemList`, `BASE_WriteMessageBin`, `BASE_ReadMessageBin`, `BASE_InitializeEffectName`, `BASE_WriteInitItem`, `BASE_ReadInitItem`, `BASE_InitializeInitItem` and `BASE_GetHttpRequest` have no callers.
- `CNPCGenerator::ReadRegion`/`DropList`/`LevelList` have no callers; `pRegion`/`NumRegion`/`Offset` are only touched by them or by the constructor.
- `WriteHeader` and `file_exists` have no callers.
- The debug dumps are unconditional production writes.

`BASE_InitializeAttribute` and `BASE_ApplyAttribute` are active and are not part of this change. `BASE_GetSum` remains because the message artifact generator uses it; `BASE_GetSum2` remains for item/skill artifacts.

## Decisions

### D1. Remove by call-site proof, not by path list

Each removal task starts from a repository-wide search for the symbol and its file path. A symbol is removed only when the search returns its definition/declaration and no live call. Tests or docs that only mention the name are updated or removed.

### D2. Keep the artifact generator boundary

`ClientArtifacts` and `BASE_GetSum2` stay. `BASE_GetSum` stays if `complete-client-artifacts` uses it for `strdef.bin`; otherwise it can be removed. The dead server readers/writers do not share code with the generator.

### D3. Remove the NPC export state with the methods

`MAPREGION`, `pRegion`, `NumRegion` and `NPCGENLIST::Offset` exist only for the dormant region/drop/level exports. Remove them together and drop the constructor `memset` for `pRegion`. `mNick`/the active spawn generator table are untouched.

### D4. Debug dumps

Remove the three `fopen(..., "a+")` blocks and their surrounding diagnostic conditions if the condition has no other effect. If the condition also drives gameplay (e.g. a message or item drop), keep the gameplay and delete only the file write.

### D5. Sequencing

The `.bin` readers/writers are removed after `add-message-and-inititem-client-artifacts` is merged, because the server no longer needs to write those files only once the build does. The other dead helpers can be removed immediately.

## Risks / Trade-offs

- **Hidden callers.** A function pointer or macro could bypass the grep; the search covers `Code`, `tests` and tools, and the build catches a missed declaration.
- **Gameplay side effects.** The debug conditions may include gameplay; each block must be reduced to its non-file behavior, not deleted blindly.
- **Generated headers.** Some legacy helpers emitted `ItemCSum.h`/`SkillCSum.h`; the current `ClientArtifacts` owns those outputs, so the dead paths can go.

## Migration Plan

1. Remove the non-`.bin` dead helpers and their declarations.
2. Remove the NPC export state and debug dumps.
3. After the client-artifact change lands, remove the `.bin` readers/writers.
4. Add a source guard/test that the removed symbols/paths do not return.
5. Run both preset builds and the full non-integration suite.

## Impact

- `Code/Basedef.{h,cpp}`, `Code/TMSrv/CNPCGene.{h,cpp}`, `Code/TMSrv/Server.{h,cpp}`, `Code/TMSrv/MobKilled.cpp`, `Code/TMSrv/ProcessSecMinTimer.cpp`, `Code/DBSrv/Server.{h,cpp}`.
- No content format, packet or database changes.
