# Proposal

## Why

B1 established the manifest, loader, converter and verifier for the small content packs. The item catalog, skills and localized text are the next dependency: they are read by both servers, they are referenced by the B1 initial/level/castle tables (which currently validate item indices only by range), and they are the prerequisite for loot and spawn content. They are also the first packs large enough to need a deliberate client-artifact workflow.

## What Changes

- Add the `items` pack, merging `itemlist.csv` and `extraitem.csv` into one row per item index, with explicit override reporting and effect identifiers resolved through the effects pack.
- Add the `skills` pack with the effective `STRUCT_SPELL` fields, including the action array and the divided affect time.
- Add the `messages` and `mob_names` packs with byte-preserving text, so legacy CP949/CP1252 bytes survive the TOML round-trip.
- Add a byte-preserving string encoding: pack strings are valid UTF-8 TOML, and every codepoint up to `U+00FF` represents one legacy byte; codepoints above that are rejected.
- Add `content-pack build --client --content <root> --output <dir>` to generate `ItemList.bin`, `SkillData.bin`, `ItemCSum.h` and `SkillCSum.h`. The servers stop writing these client-side artifacts at boot.
- Extend referential validation: item effects must exist in the effects pack, and initial/level/castle item references must exist in the item pack.
- **BREAKING** — the servers no longer read `itemlist.csv`, `extraitem.csv`, `SkillData.csv`, `Language.txt` or `MobName.txt` at runtime, and no longer generate the client artifacts.
- Keep `items`, `skills`, `messages` and `mob_names` boot-only; only guild names remain reloadable.

Out of scope: mob archetypes, spawn generators, `BaseMob` sets, `MobMerc` (still dead code), database-backed content, and the binary maps (`AttributeMap.dat`, `heightmap.dat`).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `content/content-pack`: adds the item, skill and text packs, byte-preserving strings, client artifact generation and the expanded referential checks.

## Impact

- New: `Code/content/ItemPack.*`, `SkillPack.*`, `TextPack.*`, `ByteText.*`, `Code/tools/content_pack.cpp` client-build mode, `tests/content/` additions.
- Changed: `Code/content/{Types,Packs,Serialize,Convert,LegacyApply,Loader}.*`, `Code/Basedef.cpp` (item/skill/message/mob-name readers and client writers), `Code/TMSrv/Server.cpp` (`MobName`/`Language` boot path), `CMakeLists.txt`.
- Docs: `docs/operations.md`; `settings.sample.toml` only if the content root changes (it does not).
- Operator impact: a one-time `content-pack migrate` for the new packs, then `content-pack build --client` for the client tree. The legacy files remain available for rollback to the previous binaries.
