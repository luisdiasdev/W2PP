# Tasks

## 1. TOML target and content library scaffold

- [x] 1.1 Extract the header-only TOML include directories and `TOML_HEADER_ONLY=1` definition from `w2pp_config` into a `w2pp_toml` interface target, then link it from `w2pp_config`; verify both preset builds and that `settings-migrate --help` still runs.
- [x] 1.2 Create `Code/content/` with the manifest, pack identifier, diagnostic and load-result types, add a `w2pp_content` static target and a `tests/content/ContentTests.cpp` placeholder; verify the target links into `w2pp_core` and the placeholder test is discovered by CTest.
- [x] 1.3 Add a `Code/content/LegacyApply.{h,cpp}` skeleton compiled into `w2pp_core` with one no-op apply entry point; verify both servers still build and link.

## 2. Manifest and pack loader

- [x] 2.1 Implement manifest parsing and validation (content version, pack id, file, record count, hash, consumers) and the per-process required-pack set; verify tests cover a valid manifest, a missing manifest, an unsupported version, an unknown pack id and an absent required pack.
- [x] 2.2 Implement typed table parsing with strict validation (unknown record fields, duplicate keys, missing fields, ranges) and first-error diagnostics carrying pack, file, record key, field and accepted range; verify one test per failure category.
- [x] 2.3 Implement enabled hash verification and deterministic serialization (records sorted by stable key, fixed pack order); verify a hash mismatch test and a two-run byte-identical serialization test.
- [x] 2.4 Implement the all-or-nothing load path; verify a test where a valid first pack and an invalid second pack leave no applied data.

## 3. Settings integration and check mode

- [x] 3.1 Add the `[content]` root, manifest and hash-verification keys to the settings model, key table and `settings.sample.toml`; verify defaults, override and path-resolution tests.
- [x] 3.2 Add `--check-content` to both binaries using the load/validate path without a listener, database connection or file write; verify a valid pack exits 0, an invalid pack exits non-zero with the startup diagnostic, and no file is created or modified.
- [x] 3.3 Document the content section and its precedence in `docs/operations.md`; verify the sample document passes `--check-settings` and the sample pack passes `--check-content` for both binaries.

## 4. Effects and guilds packs

- [x] 4.1 Add the effects pack schema and converter for `Common/ItemEffect.h`, apply it to the effect name table and remove the runtime header read; verify mapped entries, duplicate id/name rejection and out-of-range rejection.
- [x] 4.2 Add the guilds pack schema and converter for `Common/Guilds.txt`, apply it to both server and client guild name tables and remove both file readers; verify four-name rows, one-name rows normalized to empty client slots, duplicate key rejection and client name length rejection.
- [x] 4.3 Route `readguildname` through the pack with an atomic rebuild/swap; verify a successful reload changes the names and an invalid reload leaves the previous names in use.
- [x] 4.4 Extend `content-pack verify` to compare effects and guild globals against the legacy readers; verify it reports a deliberately corrupted name and a corrupted effect id.

## 5. Rates pack

- [x] 5.1 Add the rates pack schema with semantic fields for sanctification, quests and composition, and the legacy bounds; verify boundary tests for every field group.
- [x] 5.2 Add the converter for `SancRate.txt`, `QuestsRate.txt` and `CompRate.txt`, replaying file order and the duplicate mage keyword; verify the verifier matches the legacy last-writer result and rejects an out-of-range value.
- [x] 5.3 Apply the rates pack and remove the three runtime readers; verify a non-default quest coin and composition chance reach the game globals, and a manifest without the rates pack fails TMSrv startup.

## 6. Initial items, level items and castle quests

- [x] 6.1 Add the initial-items pack, enforce the 256-item cap, apply it and remove the CSV reader; verify a cap overflow is rejected and a normal row reaches the initial item table.
- [x] 6.2 Add the level-items pack with source rows (`class`, `build`, `level`, `item`), reproduce the all-class and all-build expansion in the apply step and remove the reader; verify the expanded cells and an out-of-range level.
- [x] 6.3 Add the castle-quests pack with effective experience prizes, prizes and flags, apply it and remove the reader; verify prize slots, the experience-prize mapping and the 64-entry cap.
- [x] 6.4 Extend the verifier to compare initial items, expanded level items and castle quest entries against the legacy readers; verify one corrupted cell and one corrupted prize are reported.

## 7. Converter tool and migration

- [x] 7.1 Implement the `content-pack migrate` command with source-root arguments, dry-run, per-record `mapped`/`defaulted`/`rejected` reporting, refusal to overwrite and non-zero exit on rejects; verify each behavior with a unit test.
- [x] 7.2 Implement the `content-pack verify` command entry point, including the legacy-oracle snapshot/restore flow and first-mismatch reporting; verify a golden fixture tree passes and a single corrupted pack record fails.
- [x] 7.3 Implement `content-pack lint` for standalone range and referential checks across the B1 packs; verify it passes the golden fixture and reports a bad guild key and a bad level item.
- [x] 7.4 Verify the manifest hashes and pack bytes are stable across two migrations of the same fixture tree.

## 8. Integration, cleanup and verification

- [x] 8.1 Update the TMSrv and DBSrv smoke trees to generate a minimal manifest and packs; verify every registered CTest passes or skips as designed.
- [x] 8.2 Remove the six legacy readers and grep the tree for `ItemEffect.h`, `SancRate.txt`, `QuestsRate.txt`, `CompRate.txt`, `Guilds.txt`, `InitItem.csv`, `LevelItem.txt` and `CastleQuest.txt`; verify only the converter, fixtures and documentation reference them, and that the untouched `MobMerc` path still compiles.
- [x] 8.3 Update `docs/operations.md` with the pack layout, migration, check mode, reload rules and rollback; verify the documented commands against the fixture tree.
- [x] 8.4 Run the full pass: both preset builds, unit tests, database integration tests, smoke tests, `--check-content`, and `content-pack migrate` followed by `verify` on the fixture; verify no failures or unexpected skips.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived content spec and the updated operations documentation agree.
