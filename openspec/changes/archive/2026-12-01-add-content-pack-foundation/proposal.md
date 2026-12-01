# Proposal

## Why

With deployment settings consolidated, the remaining active content readers are still six ad-hoc formats: a C header parsed at runtime (`ItemEffect.h`), three keyword/positional rate files, a guild-name file read by two different parsers, a CSV of initial items, a positional level-item table and a sectioned castle-quest file. They fail open (silently keeping compiled defaults), skip malformed records without a diagnostic, and each reimplements bounds, comments and section rules. This is the cheapest slice of content to consolidate, and it establishes the manifest, loader, converter and fidelity tests that the item, mob and spawn work will reuse.

## What Changes

- Add a versioned content pack under the shared content tree: `content/manifest.toml` plus one TOML table file per pack.
- Add `w2pp_content`, a library that parses, validates and applies the packs into the existing legacy globals without changing gameplay code.
- Add `content-pack` with `migrate` (legacy tree → pack, read-only on the source), `verify` (legacy readers vs pack loader, field by field) and `lint` (standalone referential checks).
- Add `--check-content` to both servers: validate the manifest and packs without binding a listener, connecting to the database or writing a file.
- Add a `[content]` section to `settings.toml` for the content root, manifest path and optional hash verification.
- Convert the six active low-risk packs: `effects`, `rates` (sanctification, quests, composition), `guilds`, `init_items`, `level_items` and `castle_quests`.
- **BREAKING** — the servers no longer read `ItemEffect.h`, `SancRate.txt`, `QuestsRate.txt`, `CompRate.txt`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt` or `CastleQuest.txt` at runtime. A missing or invalid pack prevents startup.
- Replace the current fail-open behavior (missing file keeps compiled defaults; bad line is skipped) with fail-closed validation that names the pack, record and field.
- Keep guild names reloadable through the existing `readguildname` command, now sourced from the pack.

Out of scope for this change: items (`itemlist.csv`/`extraitem.csv`), skills, language messages, mob names, mob archetypes, spawn generators, `BaseMob` sets, `MobMerc` (its loader has no callers and is deliberately left untouched), `Admin.txt`/`Mac.txt`, and any database-backed catalog. Deferred packs are the follow-up B2/B3 changes.

## Capabilities

### New Capabilities

- `content/content-pack`: a versioned, validated content pack with a manifest, typed tables, referential validation, a fidelity converter, a check mode and a defined reload contract.

### Modified Capabilities

- `config/server-settings`: adds the content pack location (root, manifest, hash verification) to the settings document.

## Impact

- New: `Code/content/` (manifest model, pack loader, validation, apply adapter), `Code/tools/content_pack.cpp`, `tests/content/`.
- Changed: `Code/config/Settings.{h,cpp}` and `settings.sample.toml` (content section), `Code/Basedef.cpp` (effect names, guild names, initial items), `Code/TMSrv/Server.cpp` (level items), `Code/TMSrv/CReadFiles.cpp` (rates), `Code/TMSrv/CCastleZakum.cpp` (castle quests).
- Build: `CMakeLists.txt` (new `w2pp_content` library, CLI target, test registration). No new third-party dependency: the packs and manifest use TOML and reuse the existing header-only parser setup.
- Tests: `tests/content/ContentTests.cpp`, `PackTests.cpp`, `FidelityTests.cpp`, plus updates to the TMSrv/DBSrv smoke trees to generate a pack instead of the legacy files.
- Docs: `docs/operations.md` content section and runtime tree, `settings.sample.toml`.
- Operator impact: a one-time `content-pack migrate` per content tree. The legacy files are only read and remain usable for rollback to the previous binaries.
