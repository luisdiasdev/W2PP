# Proposal

## Why

Mobs and spawns are the last large legacy content surface: each archetype is a binary `STRUCT_MOB` file under `npc/`, `Boss/`/`boss/`, `BaseSummon/` or `BaseMob/`, and `NPCGener.txt` embeds a full mob copy in every spawn section. The result is duplicated data, references by filename, a case-sensitive `Boss`/`boss` split that already diverges on Linux, and no way to validate that a spawn points at a real mob. B1 and B2 built the manifest, loader, byte-text and converter machinery; B3 uses it to make mobs and spawns reviewable data and removes the per-file binary tree.

## What Changes

- Add the `mobs` pack with `npc` and `boss` namespaces. Each row is a complete mob record with sparse equipment/carry slots, both scores and the remaining `STRUCT_MOB` fields.
- Add the `summons` pack: slots `0..49`, each with an embedded mob record replacing the 40 hard-coded `BaseSummon` reads.
- Add the `base_mobs` pack: classes `0..3`, each with an embedded mob record replacing the four `BaseMob` files read by DBSrv.
- Add the `spawns` pack: generator index, timing/group settings, leader and follower references into the `npc` namespace, up to five segments and optional fight/flee/die action lines.
- Replace the runtime file reads: `ReadMob`/`CreateMob` look up the pack, `CNPCSummon::Initialize` reads the summon slots, DBSrv `LoadBaseMobSet` reads the base records, and `mNPCGen.ReadNPCGenerator` is replaced by the spawn pack.
- Preserve spawn indices, `NumList` and the per-spawn `Leader`/`Follower` copies so `GenerateMob`, the Kefra towers and the hard-coded event indices continue to work.
- Make `reloadmob` reload the spawn pack and `readmobbase` reload the base mob pack, with validation before apply; `mobs` and `summons` stay boot-only because live mobs hold copies.
- **BREAKING** — the servers no longer read `npc/`, `Boss/`, `boss/`, `BaseSummon/`, `BaseMob/` or `NPCGener.txt` at runtime. Missing or invalid mob/spawn content prevents startup.
- Normalize the `Boss`/`boss` directory split to one `boss` namespace and report collisions during migration.
- Keep `MobMerc`, `Regions`, `Drop/*` and `LevelList/*` untouched; `MobMerc` remains dead and is not activated.

Out of scope: the database catalog, the client protocol, `MobMerc`, the binary maps and the compiled `pSummonBonus` table.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `content/content-pack`: adds the mob, summon, base-mob and spawn packs, their referential checks, the new reload behavior and the expanded converter/verifier.

## Impact

- New: `Code/content/MobPack.*`, `SpawnPack.*`, `Code/content/SummonOrder.*` (legacy slot table for migration), `tests/content/` additions.
- Changed: `Code/content/{Types,Packs,Serialize,Convert,LegacyApply,ContentRuntime,Loader}.*`, `Code/TMSrv/Server.cpp` (`ReadMob`, `CreateMob`, `Reboot`, reload command), `Code/TMSrv/CNPCGene.*`, `Code/DBSrv/App.cpp` (`LoadBaseMobSet`), `CMakeLists.txt`.
- Docs: `docs/operations.md` runtime tree, content packs and reload rules.
- Operator impact: a one-time `content-pack migrate` for the mob/spawn packs. The legacy binary tree stays available for rollback to the previous binaries.
