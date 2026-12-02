# Design

## Context

See `proposal.md` for motivation and `specs/content/content-pack/spec.md` for the behavior contract. B1/B2 (merged as `90e9d5d` and `91bbc4f`) provide the manifest, typed pack parser, byte-text helper, deterministic TOML serializer, converter/verifier, `LegacyApply` and the runtime snapshot. B3 extends those seams:

- `PackId`, `kPackOrder`, `Snapshot` and `RequiredFor` in `Code/content/Types.h`.
- `ParsePackText`/`RecordCount` in `Packs.cpp`, `SerializePack` in `Serialize.cpp`.
- `ConvertLegacy`/`WritePackSet`/`VerifyPackSet`/`LintPackSet` in `Convert.cpp`.
- `LegacyApply` in `Code/content/LegacyApply.cpp` (compiled into `w2pp_core`).

The legacy mob surface is wider than `npc/`:

- `npc/<Name>` — spawn leaders/followers and the `GATE` mob.
- `Boss/<Name>` and `boss/<Name>` — event mobs created by `CreateMob`; the two spellings already diverge on case-sensitive filesystems.
- `BaseSummon/<Name>` — 40 hard-coded slots in `CNPCSummon::Initialize`; several names repeat across slots.
- `BaseMob/{TK,FM,BM,HT}` — the four DBSrv character base sets.
- `NPCGener.txt` — sectioned generators that embed a full `STRUCT_MOB` copy for the leader and follower in every section.

`ReadMob` is also called at runtime by `CreateMob`, so the file-reader replacement must serve both boot content and event spawns.

## Goals / Non-Goals

**Goals:**

- One typed mob record reused by the `mobs`, `summons` and `base_mobs` packs.
- Spawn generators that reference mobs by name instead of embedding a duplicate record.
- Preserve spawn indices, `NumList`, event constants and the existing `ReadMob`/`CreateMob` call sites.
- Normalize the `Boss`/`boss` split and surface collisions during migration.
- Keep the pack operator-managed outside the repository, consistent with the B2 decision.

**Non-Goals:**

- `MobMerc` (dead code), `Regions`, `Drop/*`, `LevelList/*`, the binary maps and `pSummonBonus`.
- Database-backed content.
- A binary content cache; it is a follow-up only if measurements show TOML boot time is unacceptable.
- Changing the client protocol or the runtime `pMob` layout.

## Decisions

### D1. TOML with compact, sparse mob records

`mobs.toml`, `summons.toml`, `base_mobs.toml` and `spawns.toml` use TOML arrays-of-tables, reusing the B1/B2 parser and serializer. A mob record is large, but only non-empty equipment/carry slots are written, as `[[mob.equip]] slot = N item = [index, e0, v0, e1, v1, e2, v2]`. A typical mob is a few hundred bytes of TOML; a filesystem with thousands of archetypes stays in the single-digit to low-tens of MB, generated and sorted by key.

Alternatives considered: JSONL for mobs (smaller, but adds a parser dependency and an encoding boundary now); one binary bundle (fast but opaque and not diff-friendly); one file per mob (the current problem).

### D2. Three wrappers around one `MobSpec`

- `mobs.toml`: `[[mob]] namespace = "npc" | "boss"` plus the record; key `(namespace, name)`.
- `summons.toml`: `[[summon]] slot = 0..49` with a nested `[summon.mob]` record; key `slot`.
- `base_mobs.toml`: `[[base_mob]] class = 0..3` with a nested `[base_mob.mob]` record; key `class`.

Separate wrappers avoid a global mob namespace where `npc/Lobo` and `BaseSummon/Lobo` can legitimately differ, and keep DBSrv from loading summon/npc data it does not need. The three packs share the `MobSpec` parser and apply helper.

Alternatives considered: one `mobs.toml` with a `kind` field and separate slot/class maps (more cross-references, harder validation); separate summon/base files per record (reintroduces the file tree).

### D3. `MobSpec` maps the effective `STRUCT_MOB`

Fields: `name`, optional `mob_name`, `clan`, `merchant`, `guild`, `class`, `rsv`, `quest`, `coin`, `exp`, `spx`, `spy`, `score`, `equip`, `carry`, `learned_skill`, `magic`, `score_bonus`, `special_bonus`, `skill_bonus`, `critical`, `save_mana`, `skill_bar`, `guild_level`, `regen_hp`, `regen_mp`, `resist`.

`score` holds `STRUCT_SCORE` (level, ac, damage, merchant, attack_run, direction, chaos_rate, max_hp, max_mp, hp, mp, str, int, dex, con, special[4]). Both `BaseScore` and `CurrentScore` are set from it, matching `ReadMob`/`LoadBaseMobSet`, which overwrite the base score with the current score.

`mob_name` is the `STRUCT_MOB.MobName` bytes. For `mobs`/`summons` it defaults to the key because `ReadMob` restores the preset name; for `base_mobs` it carries the file’s value. `name` and `mob_name` are byte-text (B2 rule) and limited to `NAME_LENGTH`.

Equipment slots are `0..15`, carry slots `0..63`; item values are `[index, effect0, value0, effect1, value1, effect2, value2]` with item indices in `0..6499` and effect/value bytes in range. The applier zeroes the destination `STRUCT_MOB` first and sets every named field, so padding stays deterministic.

### D4. Spawns reference mobs and preserve indices

`spawns.toml` rows: `index` (`0..8191`), `minute_generate`, `max_mobs`, `min_group`, `max_group`, `route_type`, `formation`, `leader`, `follower`, `segments` (up to five, each `x`, `y`, `range`, `wait`, `action`) and optional `fight_action`, `flee_action`, `die_action` (four strings each).

- `leader`/`follower` resolve in the `npc` namespace; an empty name leaves a zeroed record, matching `Leader: 0`.
- The applier copies the resolved mob into `mNPCGen.pList[index].Leader/Follower`, sets `Mode = MOB_USE` when either is present, sets `NumList = max(index) + 1`, zeroes `CurrentNumMob`/`NumOld` and leaves `Offset` unused.
- Missing references, duplicate indices, a sixth segment and overlong actions are rejected at load.
- The legacy parser never populated `FightAction`/`FleeAction`/`DieAction`; the pack accepts them but migrated data leaves them empty, so existing content stays silent.

Alternatives considered: keep embedding full mob copies in each spawn (duplication and drift); reference a numeric mob id (would require renumbering the legacy name-keyed content).

### D5. `ReadMob` becomes a content lookup

`ReadMob(STRUCT_MOB*, char *dir)` keeps its signature and return convention. It lowercases `dir`, resolves `npc` or `boss` in the current snapshot, builds the `STRUCT_MOB`, applies `BASE_GetEnglish` to the name, and returns false with a log line when the mob is absent. `CreateMob` therefore keeps working for event mobs, and the `Boss`/`boss` case split collapses into one namespace.

`CNPCSummon::Initialize` stops hard-coding 40 file reads and fills `Mob[slot]` from the summons pack. The four DBSrv base sets come from `base_mobs`.

### D6. The legacy summon slot table lives in the converter

The 40 slot names are currently code in `CNPCSummon::Initialize`. The converter carries a `SummonOrder` table mirroring it (slot 0–39), and the verifier runs the legacy initializer as the oracle before the cutover. After B3 the slot mapping is data; a future content change does not need a recompile. Slots 40–49 stay empty.

Alternatives considered: parse `CNPCGene.cpp` at migration time (fragile); add a new legacy text file (defeats the purpose).

### D7. Reload scope

- `spawns` is reloadable through `reloadmob`: load and validate the new pack against the current mob snapshot, then apply into `mNPCGen` in place. Existing live mobs keep their copied `STRUCT_MOB`, matching the legacy reload.
- `base_mobs` is reloadable through `readmobbase`; it replaces `g_pBaseSet`.
- `mobs` and `summons` are boot-only: `CreateMob` would otherwise change archetypes mid-run, and live mobs already hold copies. A reload request is rejected with a diagnostic.

### D8. Converter and verifier

The converter walks `npc/`, `Boss/`, `boss/`, `BaseSummon/` and `BaseMob/`, reads each `STRUCT_MOB`, and reads `NPCGener.txt` for the generator table. It normalizes `Boss`/`boss`, reports a collision when both directories contain the same name with different bytes, and reports every converted/rejected record.

The verifier:
1. runs the legacy `ReadMob`, `mNPCGen.ReadNPCGenerator`, `mSummon.Initialize` and `LoadBaseMobSet` against the source tree;
2. snapshots the resulting `STRUCT_MOB`/`NPCGENLIST` fields;
3. applies the pack;
4. compares the defined fields (not padding), the generator indices, `NumList`, segments, actions and summon/base slots.

Output order is deterministic: mobs by `(namespace, name)`, summons by slot, base mobs by class, spawns by index.

### D11. Legacy mob layout variants

Deployed trees may contain three `STRUCT_MOB` layouts: the current 816-byte
record, the 756-byte 2023-era `STRUCT_MOB_OLD`, and a 920-byte variant that
appends 164 bytes of client-only data to the old layout. The converter detects
the layout by exact file size, maps the old short score, byte `Regen`/`Resist`
fields and 32-bit `Exp`/`HomeTown` positions, and ignores the 920-byte
appendix. Unknown sizes are rejected with the accepted list.

Real trees also contain data the schema treats as invalid. The converter
reports these as `defaulted` rather than aborting the migration: equipment or
carry item indexes outside the item table are dropped, negative experience is
cleared, and `NPCGener.txt` references are matched to the exact pack key using
Windows' case-insensitive and trailing-dot rules (for example `Cap.Explor.`
becomes `Cap.Explor`). Spawn timing and segment fields keep the full signed
range so legacy sentinels such as `-1` survive.

### D9. Memory and scale

`mNPCGen.pList` is already roughly 24 MB because each generator stores two full mob copies; the snapshot stores compact `MobSpec` rows instead of another `STRUCT_MOB` array. `Apply` copies from the snapshot into the existing globals, so the additional peak is the parsed TOML, which the loader releases after apply.

Measure both parse time and peak memory on the real content tree. If boot time or 32-bit memory is unacceptable, add a generated binary cache (validated by the manifest hash) as a separate change rather than complicating the text format.

### D10. Database bridge

The `mobs`, `summons`, `base_mobs` and `spawns` schemas are the shape a future `catalog` schema can export: `mob_archetype`, `mob_equipment`, `mob_carry`, `summon_slot`, `base_mob`, `spawn_generator`, `spawn_segment` and `spawn_action`. No database code is part of B3; the pack remains the snapshot boundary.

## Risks / Trade-offs

- **`STRUCT_MOB` field coverage** → the schema and applier are field-by-field; the verifier compares every defined field and ignores padding, so a missed field is caught.
- **`Boss`/`boss` collision** → the converter normalizes and reports conflicting duplicates instead of silently choosing one; identical duplicates are merged.
- **Spawn indices are load-bearing** → explicit `index` values and a `NumList = max + 1` rule; the verifier compares the generator table, including the Kefra/event indices.
- **TOML size and 32-bit boot time** → sparse item arrays and a measurement task; a binary cache is the escape hatch if needed.
- **Reload expectations** → only spawns and base mobs reload; mobs/summons require a restart and say so in the diagnostic.
- **Summon slot table drift** → the converter’s table is checked against the legacy initializer by the verifier before cutover.
- **Dormant action lines** → the pack accepts fight/flee/die lines, but migrated content leaves them empty, so behavior is unchanged until an operator opts in.

## Migration Plan

1. Add `MobSpec` and the four pack IDs; extend the manifest, required sets and serializers.
2. Convert `npc/` and `Boss`/`boss/` into `mobs.toml`; verify a sample of records field by field.
3. Convert `BaseSummon/` and `BaseMob/` into `summons.toml` and `base_mobs.toml`; verify against the legacy initializers.
4. Convert `NPCGener.txt` into `spawns.toml`; verify generator indices, segments and references.
5. Replace `ReadMob`/`CreateMob`, `CNPCSummon::Initialize`, `LoadBaseMobSet` and `ReadNPCGenerator`; cut over the runtime readers.
6. Add `reloadmob`/`readmobbase` pack paths and the boot-only diagnostics.
7. Update the smoke trees, `docs/operations.md` and the runtime tree; run the full test pass.
8. Cut over: `content-pack migrate` on the real tree, `content-pack lint`, `--check-content` on both servers, then restart. Rollback is the previous binary plus the untouched legacy tree.
