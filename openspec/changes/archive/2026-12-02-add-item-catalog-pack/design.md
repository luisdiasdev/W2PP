# Design

## Context

See `proposal.md` for motivation and `specs/content/content-pack/spec.md` for the behavior contract. B1 (merged as `90e9d5d`) provides the manifest, typed pack parser, deterministic TOML serializer, converter/verifier, `LegacyApply`, the runtime snapshot and the `content-pack` CLI. B2 extends those seams rather than introducing a second content system:

- `PackId`, `kPackOrder`, `Snapshot` and `RequiredFor` in `Code/content/Types.h`.
- `ParsePackText`/`RecordCount` in `Packs.cpp`, `SerializePack` in `Serialize.cpp`.
- `ConvertLegacy`/`WritePackSet`/`VerifyPackSet`/`LintPackSet` in `Convert.cpp`.
- `LegacyApply` in `Code/content/LegacyApply.cpp` (compiled into `w2pp_core`).
- The existing TOML helper and `-malign-double`-safe header-only parser setup.

The B1 packs are small and ASCII-only. B2 introduces the first large tables and the first legacy text that is not guaranteed to be valid UTF-8.

## Goals / Non-Goals

**Goals:**

- One canonical item table with explicit effect identifiers and deterministic override handling for `extraitem.csv`.
- Skills, messages and mob names in the same pack model.
- A byte-preserving text representation that keeps legacy names exact while the files remain valid UTF-8 TOML.
- A reproducible client artifact build, and removal of the server-side artifact writes.

**Non-Goals:**

- Mob archetypes, spawn generators, `BaseMob` sets, `MobMerc` and the binary maps.
- Database-backed content.
- Changing the client protocol or the compiled `Code/ItemEffect.h` constants.
- Making items, skills or text hot-reloadable.

## Decisions

### D1. TOML remains the pack format

The item table is about 6,500 records; a generated `items.toml` with one `[[item]]` per index is roughly 3–5 MB and parses comfortably. Skills and text are smaller. Keeping TOML means no new dependency, no second parser, and the existing deterministic serializer and diagnostics continue to apply.

The serializer already emits inline item specs for level items and castle prizes; the item pack reuses that shape with an effect array of up to twelve pairs.

Alternatives considered: JSONL for the large tables (better for very large or nested records, but adds a parser dependency and an encoding boundary now); a custom CSV (reintroduces the parsing problem B1 removed).

### D2. Byte-preserving strings via `\u00XX`

Every pack string is a TOML basic string. The rule is:

- printable ASCII (`0x20`–`0x7E`, except `"` and `\`) is literal;
- every other byte (`0x00`–`0x1F`, `0x7F`, `0x80`–`0xFF`) is written as `\u00XX`;
- the loader decodes each codepoint up to `U+00FF` back to one byte and rejects a codepoint above `U+00FF`.

This keeps the file valid UTF-8 and byte-exact for CP949, CP1252 or any other single-byte legacy encoding. A Korean name becomes a run of `\u00XX` escapes, which is ugly but exact; a Latin-1 name stays readable as accented characters.

The encoder/decoder belongs in `Code/content/ByteText.{h,cpp}` and is used by every string field, including the B1 effects and guild names, so there is one rule rather than a B2-only exception. ASCII-only packs are byte-identical to today.

Alternatives considered: base64 name fields (exact but unreadable and duplicates the schema); UTF-8 canonical with conversion at load (lossy for characters outside the target encoding and requires a conversion table on both platforms).

### D3. One item table, with extra-item overrides reported

`items.toml` has one `[[item]]` per index. Fields: `index`, `name`, `mesh`, `texture`, `visual_effect` (optional, default 0), `req = [level, str, int, dex, con]`, `effects = [[id, value], …]` (up to 12, missing slots zero), `price`, `unique`, `pos`, `extra`, `grade`.

The converter reads `itemlist.csv` first, then `extraitem.csv`. A later row for an existing index wins, and the converter reports the override with both sources. The pack contains the merged result. Unknown effect names are rejected instead of reproducing the legacy `j == MAX_EFFECTINDEX` bug that writes an out-of-range effect id.

Validation: index `0..6499`, name width `ITEMNAME_LENGTH`, non-empty name, effect id `0..127` and present in the effects pack, numeric fields within the legacy field ranges.

### D4. Skills store effective values

`skills.toml` has one `[[skill]]` per index with every `STRUCT_SPELL` field. Two legacy quirks are resolved in the converter, not the loader:

- the action string is read twice into the same buffer, so the second token wins; the pack stores the effective six-byte `act` array;
- `affect_time` is divided by four during loading; the pack stores the effective value.

The loader applies the pack values directly. Indices are unique and `0..249`
(the client artifact carries 250 `STRUCT_SPELL` slots; the current legacy
catalog uses up to index 247).

### D5. Messages and mob names are explicit tables

`messages.toml` stores `{ id, text }` with `id` in `1..2000` and text below the 128-byte field. `mob_names.toml` stores `{ id, name, display }` with `id` in `0..1999` and both strings below the 16-byte field. The converter assigns mob-name ids in file order; the loader rejects duplicate ids and leaves omitted ids empty.

The text tables are TMSrv-only. They are boot-only; changing them requires a restart.

### D6. Client artifacts are built, not written by the server

`content-pack build --client --content <root> --output <dir>` loads the pack, applies items and skills, and writes `ItemList.bin`, `SkillData.bin`, `ItemCSum.h` and `SkillCSum.h` to `<dir>`.

The legacy writers XOR the tables with `0x5A`, append a random `nRand` salt and emit a `BASE_GetSum2` checksum. To stay compatible and reproducible:

- refactor the writers into parameterized helpers in `w2pp_core` that take an output directory and a salt;
- store the salts in `client.toml` in the pack root (`item.salt`, `skill.salt`), captured by `content-pack migrate` from the existing `.bin` files when present, defaulting to a fixed value with a warning when absent;
- `build --client` writes the fully merged item table (base plus extra), which is the correct client view even though the legacy server wrote `ItemList.bin` before applying `extraitem.csv`; document this as an intentional fix;
- remove the write branches from `BASE_ReadItemListFile`/`BASE_InitializeSkill` so the server never creates or rewrites the artifacts.

The format, obfuscation and checksum are covered by a golden test against a legacy fixture. The salt is covered by a preserve test.

### D7. Referential validation expands

Once the item pack is loaded, the linter and loader can verify that `init_items`, `level_items` and `castle_quests` reference existing item indices, and that every item effect references an existing effect. This turns the B1 range checks into real integrity checks. The verifier still compares effective legacy tables, so a missing item that the legacy server tolerated becomes an explicit migration reject.

### D8. Reload stays guild-only

Items, skills, messages and mob names are boot-only: live characters hold item indices, live mobs hold skill data, and the legacy server did not reload them. A reload request for these packs is rejected with a diagnostic; only `guilds` remains reloadable.

### D9. Converter and verifier extend the B1 oracle

The converter adds cases for items (with override reporting), skills, messages and mob names. The verifier snapshots `g_pItemList`, `g_pSpell`, `g_pMessageStringTable` and `g_pEnglish` after the legacy readers, applies the pack, and compares field by field. Record order is deterministic: items by index, skills by index, messages by id, mob names by id, and the manifest keeps the fixed pack order.

## Risks / Trade-offs

- **Byte escape is easy to apply inconsistently** → one `ByteText` helper used by every string field; round-trip tests cover CP949, CP1252, control bytes and ASCII.
- **Client artifact compatibility** → format/checksum golden test, salt preservation from the legacy `.bin`, and an explicit note that the merged item list differs from the legacy early write.
- **`extraitem.csv` overrides hide intent** → the converter reports every override with both sources; the pack contains the final row.
- **Large TOML files** → items are generated and sorted by index; measure the file and parse time; if they exceed the budget, move only the large packs to JSONL in a later change.
- **Text tables may contain duplicate ids** → the converter reports them as rejects; operators resolve them before cutover.

## Migration Plan

1. Extend the pack model and loader for `items`, `skills`, `messages` and `mob_names`; keep the B1 readers until each pack is verified.
2. Add the byte-text helper and migrate the B1 string fields to it; run the existing B1 verifier to confirm no change for ASCII packs.
3. Add items and skills with converters, verifiers and the expanded referential checks; cut over the item and skill readers.
4. Add messages and mob names; cut over the `Language.txt`/`MobName.txt` readers.
5. Add `content-pack build --client`, move the salts into `client.toml`, remove the server writers and add the golden artifact test.
6. Update `docs/operations.md` with the new packs and the client build.
7. Cut over: `content-pack migrate` on the legacy tree, `content-pack lint`, `--check-content` on both servers, `content-pack build --client` for the client tree. Rollback is the previous binary plus the untouched legacy tree.
