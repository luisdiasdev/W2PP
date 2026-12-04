# Tasks

## 1. Basedef dead helpers (non-.bin)

- [x] 1.1 Remove `BASE_InitializeEffectName` and `BASE_InitializeInitItem`; verify no caller and no declaration remains.
- [x] 1.2 Remove `BASE_GetHttpRequest`; verify no caller.
- [x] 1.3 Remove any Basedef helper that only existed for the removed loaders, keeping `BASE_GetSum`/`BASE_GetSum2` if the client artifact generator uses them.
- [x] 1.4 Verify `BASE_InitializeAttribute`/`BASE_ApplyAttribute` remain unchanged.

## 2. NPC export state

- [x] 2.1 Remove `CNPCGenerator::ReadRegion`, `DropList` and `LevelList` and their declarations.
- [x] 2.2 Remove `MAPREGION`, `pRegion`, `NumRegion` and `NPCGENLIST::Offset`; remove the constructor `memset` that only served them.
- [x] 2.3 Verify the active spawn table, `mNPCGen.pList`, `GenerateMob` and the merchant carry paths are untouched.

## 3. Debug and helper code

- [x] 3.1 Remove the `TesteDie.txt` write and any condition that becomes empty; preserve any gameplay in the same block.
- [x] 3.2 Remove the `AttackDieTeste.txt` and `Gethalf.txt` writes; preserve `GetInHalf`/attack behavior.
- [x] 3.3 Remove `WriteHeader` and its declaration.
- [x] 3.4 Remove `file_exists` and its declaration from DBSrv.

## 4. .bin readers and writers (after client artifacts)

- [x] 4.1 After `add-message-and-inititem-client-artifacts` is merged, remove `BASE_ReadSkillBin`/`BASE_ReadItemList`.
- [x] 4.2 Remove `BASE_WriteMessageBin`/`BASE_ReadMessageBin` and `BASE_WriteInitItem`/`BASE_ReadInitItem`.
- [x] 4.3 Remove the now-unused `SkillData.bin`, `ItemList.bin`, `ExtraItem.bin`, `UI/strdef.bin` and `InitItem.bin` references from `Code`.
- [x] 4.4 Keep `ClientArtifacts` and the `content-pack build --client` outputs intact.

## 5. Guard and verification

- [x] 5.1 Add a source/test guard that the removed symbols and legacy paths are absent from `Code` (excluding migration/tool sources and the client artifact generator).
- [x] 5.2 Run a repository-wide search for every removed path and symbol; verify only docs/migration/tests mention them where appropriate.
- [x] 5.3 Run both preset builds and the full non-integration test suite.
- [x] 5.4 Run a TMSrv smoke test that covers item use, skills, messages, initial items and a mob spawn; verify no legacy file is created.

## Workflow follow-up

- Archive after review.
- The two `.bin` task groups are blocked until the client-artifact change is merged.
