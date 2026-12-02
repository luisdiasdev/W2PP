# Tasks

## 1. Model, mob record and serialization

- [x] 1.1 Add `Mobs`, `Summons`, `BaseMobs` and `Spawns` to `PackId`, `kPackOrder`, `Snapshot` and `RequiredFor` (TMSrv requires mobs/summons/spawns, DBSrv requires base_mobs); verify a manifest with the new ids loads and an omitted required pack fails.
- [x] 1.2 Add the shared `MobSpec` model and TOML parser/serializer for both scores, scalar fields, sparse equipment/carry slots and byte-text names, with range and width validation; verify round-trip, sparse-slot, duplicate-slot and out-of-range cases.
- [x] 1.3 Add deterministic serializers for the four new packs and manifest hashes; verify two migrations of the same fixture produce byte-identical files.

## 2. Mob archetypes

- [x] 2.1 Add the `mobs` pack parser and validation for `(namespace, name)` keys with `npc`/`boss` namespaces; verify duplicate key, unknown namespace and name-width cases.
- [x] 2.2 Add the converter that walks `npc/`, `Boss/` and `boss/`, normalizes the boss namespace, reports differing duplicates as collisions and merges identical ones; verify a collision report and a clean conversion.
- [x] 2.3 Apply the mobs pack and replace the `ReadMob` file read with a namespace/name lookup, preserving the preset name and `BASE_GetEnglish` behavior; verify `CreateMob` for `npc` and `boss` mobs resolves from the pack.
- [x] 2.4 Extend the verifier to compare every defined `STRUCT_MOB` field for the mobs pack; verify a corrupted equipment slot and a corrupted score field are reported.

## 3. Summons and base mobs

- [x] 3.1 Add the `summons` pack parser, the legacy `SummonOrder` slot table in the converter and the apply step; remove the 40 hard-coded `BaseSummon` reads; verify slots 0–39, sparse 40–49 and a duplicate-slot reject.
- [x] 3.2 Add the `base_mobs` pack parser and converter for `BaseMob/{TK,FM,BM,HT}`, apply it in DBSrv and remove `LoadBaseMobSet`; verify all four classes, a missing class and a duplicate class.
- [x] 3.3 Extend the verifier to compare summon slots and base sets against the legacy initializers; verify a corrupted summon record is reported.

## 4. Spawn generators

- [x] 4.1 Add the `spawns` pack parser and validation for index, timing/group fields, up to five segments, optional fight/flee/die actions and `npc` leader/follower references; verify missing reference, duplicate index, sixth segment and overlong action cases.
- [x] 4.2 Add the converter for `NPCGener.txt`, preserving explicit indices and `NumList`, and emitting empty optional action arrays for migrated data; verify generator 397 and a sparse index round-trip.
- [x] 4.3 Apply the spawns pack into `mNPCGen`, set `NumList = max(index) + 1`, zero runtime counters and replace `ReadNPCGenerator`; verify leader/follower copies, segments and the no-file-read behavior.
- [x] 4.4 Extend the verifier to compare generator indices, `NumList`, leader/follower fields, segments and actions against the legacy reader; verify a corrupted segment is reported.

## 5. Runtime lookup and reload

- [x] 5.1 Update the boot order so mob names, mobs, summons and spawns are applied before `Reboot` builds the world; verify startup parity and a missing required pack failure.
- [x] 5.2 Route `reloadmob` through the spawns pack with full validation before apply; verify new generators are used for subsequent spawns and live mobs keep their copies.
- [x] 5.3 Route `readmobbase` through the base-mobs pack and reject reloads of boot-only mobs/summons with a diagnostic; verify a failed reload keeps the previous data.

## 6. Integration, cleanup and verification

- [x] 6.1 Update the TMSrv and DBSrv smoke trees to generate mob, summon, base-mob and spawn packs; verify every registered CTest passes or skips as designed.
- [x] 6.2 Remove the legacy mob/directory readers and grep for `NPCGener.txt`, `npc/`, `Boss/`, `boss/`, `BaseSummon/` and `BaseMob/`; verify only the converter, fixtures and documentation reference them and that `MobMerc` remains untouched.
- [x] 6.3 Update `docs/operations.md` with the mob/spawn packs, the `Boss` normalization, the reload rules and the runtime tree; verify the documented commands against the fixture tree.
- [x] 6.4 Run the full pass: both preset builds, unit tests, database integration tests, smoke tests, `--check-content`, `content-pack lint`, `migrate` + `verify`; record boot time and peak memory on the fixture and verify no failures or unexpected skips.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived content spec and `docs/operations.md` agree.
