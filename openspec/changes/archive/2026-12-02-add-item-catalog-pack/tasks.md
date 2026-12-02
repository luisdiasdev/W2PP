# Tasks

## 1. Model, byte text and serialization

- [x] 1.1 Extend `PackId`, `kPackOrder`, `Snapshot` and `RequiredFor` for `items`, `skills`, `messages` and `mob_names`, including the process-required sets (both servers for items/skills, TMSrv for text); verify a manifest with the new ids loads and an omitted required pack fails.
- [x] 1.2 Add the `ByteText` encoder/decoder and route every pack string field through it, including the existing effects and guild names; verify CP949, CP1252, control-byte and ASCII round-trip tests and that the B1 verifier still passes.
- [x] 1.3 Add deterministic serializers for the four new packs and manifest hashes; verify two migrations of the same fixture produce byte-identical files.

## 2. Item catalog

- [x] 2.1 Add the item pack schema and parser (index, name, mesh, texture, visual effect, requirements, up to twelve effects, price, unique, position, extra, grade) with range and width validation; verify valid, duplicate index, long name and bad effect id cases.
- [x] 2.2 Add the converter for `itemlist.csv` followed by `extraitem.csv`, resolve effect names through the effects pack, merge by index and report every override; verify an override report, an unknown effect name reject and a base-only item.
- [x] 2.3 Apply the item pack to the legacy item table and remove the CSV readers; verify the applied entry matches the pack and the server no longer opens `itemlist.csv` or `extraitem.csv`.
- [x] 2.4 Extend the loader/linter referential checks so initial items, level items and castle prizes must reference an existing item index; verify a missing item fails with the referencing record named.
- [x] 2.5 Extend the verifier to compare item fields and effects against the legacy reader; verify a corrupted effect value and a corrupted price are reported.

## 3. Skill catalog

- [x] 3.1 Add the skill pack schema and parser for every spell field, including the six-byte action array; verify valid, duplicate index, wrong action length and out-of-range cases.
- [x] 3.2 Add the converter, resolving the double-read action string and the divided affect time to their effective values; verify the verifier matches the legacy spell table.
- [x] 3.3 Apply the skill pack and remove the `SkillData.csv` reader; verify the applied skill matches the pack and the server no longer opens the CSV.

## 4. Messages and mob names

- [x] 4.1 Add the messages pack schema, converter, apply step and remove the `Language.txt` reader; verify a valid message, duplicate id, overlong text and an omitted id.
- [x] 4.2 Add the mob-names pack schema, converter, apply step and remove the `MobName.txt` reader; verify id assignment, both name slots, duplicate id and overlong text.
- [x] 4.3 Extend the verifier to compare the message and mob-name tables against the legacy readers; verify a corrupted text byte is reported.

## 5. Client artifacts

- [x] 5.1 Refactor the item and skill artifact writers into parameterized helpers taking an output directory and salt, with the legacy call sites delegating to them; verify the legacy output is unchanged for an ASCII fixture.
- [x] 5.2 Add `content-pack build --client --content <root> --output <dir>` and `client.toml` salts captured by `migrate`; verify the four artifacts are created, the salt is preserved and the merged item view includes extra-item overrides.
- [x] 5.3 Remove the runtime artifact writes from item and skill loading; verify a server boot creates or rewrites no client artifact.
- [x] 5.4 Add a golden format/checksum test comparing the generated artifacts with the legacy writer output; verify a deliberate checksum change fails the test.

## 6. Integration, cleanup and verification

- [x] 6.1 Update the TMSrv and DBSrv smoke trees to stage the pack and run `content-pack build --client`; verify every registered CTest passes or skips as designed.
- [x] 6.2 Remove the five legacy readers and grep the tree for `itemlist.csv`, `extraitem.csv`, `SkillData.csv`, `Language.txt` and `MobName.txt`; verify only the converter, fixtures and documentation reference them.
- [x] 6.3 Update `docs/operations.md` with the item/skill/text packs and the client build; verify the documented commands against the fixture tree.
- [x] 6.4 Run the full pass: both preset builds, unit tests, database integration tests, smoke tests, `--check-content`, `content-pack lint`, `migrate` + `verify`, and `build --client`; verify no failures or unexpected skips.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived content spec and `docs/operations.md` agree.
