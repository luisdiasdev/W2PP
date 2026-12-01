# Design

## Context

See `proposal.md` for motivation and `specs/content/content-pack/spec.md` for the behavior contract. This change builds directly on the merged settings work (`1d27df4`):

- `w2pp_config` already owns TOML parsing and exposes a `LoadResult`/`Diagnostic` style with file/key/line/range.
- The vcpkg `tomlplusplus` library cannot be linked on the 32-bit targets because it is built without `-malign-double`; the project compiles the headers in its own translation units with `TOML_HEADER_ONLY=1`. B1 must follow the same rule.
- Both servers already load content through `BASE_InitializeBaseDef()` before the listener/DB link, and `TMSrv::Reboot()` calls it plus `BASE_InitializeMessage`/`BASE_InitializeMobname`.

Active readers in scope: `BASE_InitializeEffectName` (`Common/ItemEffect.h`), `ReadSancRate`/`ReadQuestsRate`/`ReadCompRate` (`Settings/*.txt`), `BASE_InitializeGuildName` and `BASE_InitializeClientGuildName` (`Common/Guilds.txt`), `BASE_InitializeInitItem` (`InitItem.csv`), `ReadLevelItemConfig` (`LevelItem.txt`) and `CCastleZakum::ReadCastleQuest` (`Settings/CastleQuest.txt`).

Deliberately excluded:

- `ReadMobMerc` is dead code with no callers, `pMobMerc` is never populated, and its parser has an out-of-bounds path. Converting it would silently activate a feature. B1 leaves it untouched and records it as a separate decision.
- `ReadRegion`, `DropList`, `LevelList`, `Regions.txt`, `Drop/*` and `LevelList/*` are also unused and are not part of the pack.

## Goals / Non-Goals

**Goals:**

- One manifest and typed pack tables for the six active, low-risk content areas.
- A loader that fails closed with a precise diagnostic and never partially applies.
- A converter and verifier that prove field-level parity with the legacy readers before cutover.
- A content location that lives in the existing settings document.
- No new third-party dependency.

**Non-Goals:**

- Items, skills, messages, mob names, mob archetypes, spawn generators, `BaseMob` sets and `MobMerc`.
- Database-backed content; the pack schema is designed to be exportable to it later.
- Client artifacts (`ItemList.bin`, `SkillData.bin`, `ItemCSum.h`, `SkillCSum.h`) and the compiled `Code/ItemEffect.h` constants.
- Making boot-only content hot-reloadable.

## Decisions

### D1. TOML for B1, with a shared header-only TOML target

Every B1 pack is small enough for TOML arrays-of-tables: effects (≤128), rates/quests, guilds (sparse), initial items (≤256), level items (sparse), and castle quests (≤64). Reusing TOML keeps the dependency surface unchanged and preserves the settings conventions.

Extract the existing toml++ setup into a `w2pp_toml` INTERFACE target that carries `TOML_HEADER_ONLY=1` and the include directories; link it from `w2pp_config` and `w2pp_content`. Do not link `tomlplusplus::tomlplusplus` on the 32-bit targets.

Alternatives considered: JSON/JSONL now (deferred to B2 where the item/mob tables justify it); a custom line format (reintroduces the parsing and diagnostics problem this change removes).

### D2. Separate the ABI-free model from the legacy apply step

`w2pp_content` contains the manifest, typed pack structs, parser, validation, serialization and diagnostics. It does not include `Basedef.h`, so its tests stay independent of the 32-bit layout flags.

`Code/content/LegacyApply.{h,cpp}` is compiled into `w2pp_core` and copies a validated snapshot into the existing globals (`EffectNameTable`, rate arrays, `g_pGuildName`, `g_pClientGuildName`, `g_pInitItem`/`g_dwInitItem`, `LevelItem`, `CastleQuest`). Gameplay code keeps reading the same globals.

Alternatives considered: passing a content parameter through every consumer (broad, risky); putting the loader in `Basedef.cpp` (untestable in isolation, as with settings).

### D3. Manifest with explicit pack IDs and consumers

`content/manifest.toml`:

```toml
content_version = 1

[[pack]]
id = "effects"
file = "effects.toml"
records = 96
sha256 = "..."
consumers = ["dbsrv", "tmsrv"]
```

The process declares its required pack set: both servers need `effects`, `guilds` and `init_items`; TMSrv additionally needs `rates`, `level_items` and `castle_quests`. The loader rejects an unknown `id`, a required pack that is absent, a record-count mismatch and, when enabled, a hash mismatch.

Rationale: a manifest is the only place that can answer "did the operator deploy a complete pack?" and it is the future bridge to a database catalog export.

### D4. Content location lives in `settings.toml`

Add a top-level section:

```toml
[content]
root = "../../Common"
manifest = "content/manifest.toml"
verify_hashes = false
```

Paths resolve relative to the executable directory, consistent with `settings.toml`. Defaults match the current `../../Common` tree. Both servers validate the section; the importer ignores it. A missing manifest is fatal, not a fallback to the legacy files.

### D5. Hard cutover, fail closed

The six legacy readers are removed in the same change series. Missing files, unknown records and out-of-range values are fatal instead of silently retaining compiled defaults or skipping a line. The legacy tree is read only by `content-pack migrate` and is never modified, so rollback is a binary swap.

This intentionally changes a long-standing fail-open behavior. The migration report (`mapped`/`defaulted`/`rejected`) is the operator's safety net and must be run before cutover.

### D6. Semantic fields for rates, not legacy keyword order

The legacy rate files dispatch on keyword strings, including the CP949-mangled duplicate `ÂMAGO` that writes the same mage table as `PO`, and composition keys that feed both probabilities and additive modifiers. A pack that copied keywords would preserve the ambiguity.

`rates.toml` stores the effective tables with semantic names: `sanctification.po[]`, `sanctification.pl[]`, `sanctification.po_grade[]`, `sanctification.pl_grade[]`, `quests.exp[][]`, `quests.coin[]`, `quests.level[][]`, and named composition fields (`ehre`, `tiny_base`, `odin_rate`, `item_sanc_add`, `item_sanc_subtract`, `anvil_chance`, …). The converter replays the legacy file order and resolves duplicate keywords to the effective value; the verifier compares the resulting globals, so a last-writer quirk is preserved exactly once.

### D7. Guild names populate both tables, with empty client slots normalized

The pack stores one row per `(group, server, guild)` with `names[1..4]`. `LegacyApply` writes `g_pGuildName` from the first name and `g_pClientGuildName` from all four, preserving the two legacy parsers' different consumers.

A legacy line with fewer than four names leaves the extra client slots undefined in the old parser (uninitialized stack). The pack normalizes missing names to empty strings; the verifier compares the defined names and treats the formerly undefined slots as empty. This is a deliberate bug fix, not a fidelity break.

Guild names are the only B1 pack that remains reloadable, through the existing `readguildname` command. Reload builds a new table, validates it, then swaps; on failure the old table stays in use.

### D8. Preserve the level-item and castle-quest apply rules

`level_items.toml` stores the source rows (`class`, `build`, `level`, `item`), not the expanded 4×4×400 matrix. `LegacyApply` reproduces the legacy expansion for `class == 4` and `build == 4`, so the pack stays sparse and the behavior is identical.

`castle_quests.toml` stores the effective `exp_prize[6]` array and `party_prize` flag, because the legacy keys map onto the same array in a non-obvious order (`EXPPRIZE_CELESTIAL` writes two slots, `EXPPRIZE_SUBCELESTIAL` overwrites the mortal slot). The converter replays the key order; the verifier compares the array.

`init_items.toml` enforces the `MAX_INITITEM` cap that the legacy loader lacks, and rejects positions/indices outside the grid/item range.

### D9. The verifier uses the legacy readers as an oracle

`content-pack verify` links `w2pp_core` and:

1. sets the working directory to the legacy tree and calls the existing readers;
2. copies the resulting globals into a local snapshot;
3. clears the globals and applies the pack;
4. compares field by field (arrays by index, guild names by key, level items by expanded cell, castle quests by entry and slot).

The copy/clear step is safe because B1's tables are small. The tool reports the first mismatch with its table and field.

Alternatives considered: a second process with a canonical dump (more plumbing); refactoring every reader to take a target (larger, riskier).

### D10. Diagnostics mirror the settings model

`content::Diagnostic` carries pack id, file, record key, field and message; `Text()` produces the operator line. The first failure aborts the load. Record keys are the natural identity (effect id, rate field, guild triple, level item triple, castle entry id, init item ordinal).

### D11. Deterministic output

Pack records are sorted by their stable key before serialization, and the manifest lists packs in a fixed order. `content-pack verify` can therefore compare bytes, and two migrations of the same input produce identical files. Content version and manifest path are logged at startup and included in `BuildStatusText()`.

### D12. Boot-only versus reloadable

Only `guilds` is reloadable in B1. `effects`, `rates`, `level_items`, `castle_quests` and `init_items` are boot-only: they are consumed by live combat/items or by world construction, and the legacy server did not reload them either. A reload request for a boot-only pack produces a diagnostic and changes nothing.

## Risks / Trade-offs

- **Semantic quirks are easy to get wrong** (`ÂMAGO`, castle exp slots, level-item expansion, guild empty names) → the verifier compares the resulting globals, not the text; fixtures include each quirk.
- **Fail-closed rejects existing data** → `content-pack migrate --dry-run` reports every rejected record before cutover; the legacy tree remains for rollback.
- **TOML volume for level items or castle prizes** → sparse source rows and sparse prize slots; measure the generated files and add a compact table only if a pack becomes unwieldy.
- **Guild normalization changes undefined slots** → documented as intended; verifier treats the legacy undefined slots as empty rather than comparing garbage.
- **`[content]` changes the settings schema** → update `settings.sample.toml`, the key table tests and `docs/operations.md` in the same group.
- **32-bit TOML ABI** → reuse the existing header-only target; do not link the vcpkg static library.
- **Operator expectation of `MobMerc`** → it is inert today; B1 explicitly does not activate it.

## Migration Plan

1. Land `w2pp_content`, the manifest model, loader/validation and unit tests; no legacy reader is removed yet.
2. Add `[content]` to settings and `--check-content` to both binaries; keep the existing readers for the moment so the tree still boots.
3. Add `content-pack migrate/verify/lint` and the legacy-oracle fixtures.
4. Swap packs in this order, each with a verifier run: `effects` → `guilds` → `rates` → `init_items` → `level_items` → `castle_quests`.
5. Update the integration smoke trees, `docs/operations.md` and the runtime tree; remove the six readers.
6. Cut over: run `content-pack migrate` on the content tree, then `--check-content` on both binaries, then start them. Rollback is the previous binary plus the untouched legacy tree.
