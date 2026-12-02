# Design

## Context

See `proposal.md` for motivation and `specs/content/content-pack/spec.md` for the behavior contract. B1–B3 provide the manifest, typed pack parser, byte-text helper, deterministic TOML serializer, converter/verifier and the runtime apply layer. The merchant feature is the last dormant content path:

- `CReadFiles::ReadMobMerc` is never called.
- `ParseMobMercString` reads the line into `str1/str2/str3`, then reparses **`str2`**; for `Item_0: 5338 0 0 0 0 0 0 - 5` it only sees `5338`, so effects and stock stay zero.
- `GenerateMob`, `ProcessSecMinTimer` and `_MSG_Buy` use `GenerateIndex == 0` as an “unconfigured” sentinel; zero is a valid generator index.
- The example tree contains a real merchant: slot 0, `Merc_Zakum`, generator 6500, one item, 86400-second timers.

The pack model already has the right shape for a small TOML table, so this change adds a merchant pack and fixes the runtime rather than deleting the feature.

## Goals / Non-Goals

**Goals:**

- One `merchants` pack with explicit slots, generator links, timers and sparse stock rows.
- An explicit active state so generator 0 is valid and unconfigured rows cannot match.
- Correct carry copy, restock/reborn and purchase stock behavior.
- Startup loading and a dedicated `reloadmobmerchant` command.
- A converter that parses the real legacy line format and a verifier that compares the applied table.

**Non-Goals:**

- The dead-code cleanup (separate change), including the `Regions`/`Drop`/`LevelList` removal.
- Removing `UI/strdef.bin`/`InitItem.bin` generation; those have no pack-based client generator yet.
- Persisting merchant stock across restarts; the legacy stock was in memory.
- Database-backed merchants.

## Decisions

### D1. `merchants` pack schema

TMSrv-only pack, `merchants.toml`:

```toml
[[merchant]]
slot = 0
mob_name = "Merc_Zakum"
generate_index = 6500
renew_seconds = 86400
reborn_seconds = 86400

[[merchant.item]]
slot = 0
item = [5338, 0, 0, 0, 0, 0, 0]
stock = 5
```

- `slot` `0..127`, unique; `generate_index` `0..8191`, unique and present in `spawns`.
- `mob_name` is byte-text, `NAME_LENGTH`; it is metadata for diagnostics and a linter warning if it is absent from the `npc` mobs pack.
- `renew_seconds`/`reborn_seconds` are non-negative; `0` disables that timer.
- `item.slot` `0..63` unique per merchant; `item` is `[index, e0, v0, e1, v1, e2, v2]`; `stock` non-negative.

The pack identity is the merchant slot, not the generator, so operators can have one merchant per generator without ambiguity. Duplicate generators are rejected because `GenerateMob`/buy resolve by generator.

### D2. Explicit `Active`, generator 0 is valid

Add `Active` to `STRUCT_MERC`. `pMobMerc` is zeroed at boot; the pack apply sets `Active` and the configured fields. The three consumers switch from the zero sentinel to `Active`:

- `GenerateMob`: copy carry for the first active merchant whose `GenerateIndex` equals the generated index; remove the `index == 0` skip.
- `ProcessSecMinTimer`: skip inactive rows; apply each timer independently (`renew_seconds > 0`, `reborn_seconds > 0`).
- `_MSG_Buy`: search only active rows; if none match, normal purchase; if one matches, check and decrement `Stock[TargetInvenPos]`.

This makes generator 0 usable and removes the latent false “no stock” path for a shop mob whose `GenerateIndex` is 0.

### D3. Timers are seconds, not legacy `* 2`

`RenewTime`/`RebornTime` are stored and applied as seconds. The legacy loader multiplied by two; that is removed. `86400` means one day, which matches the file’s intent and the operator-facing names. The migration report notes the semantic change for trees that relied on the old doubling.

### D4. Startup and reload

At startup, `content::Apply` fills the merchant table before the timer and any `GenerateMob` call. The existing `pMobMerc` zeroing stays as the pre-apply reset.

`reloadmobmerchant` loads the merchant pack, validates generator references against the current spawn snapshot, applies into a temporary `STRUCT_MERC[128]`, and copies it into `pMobMerc` only on success. `reloadmob` remains spawn-only. Stock resets from the pack on reload, matching a boot load.

Alternatives considered: include merchants in `reloadmob` (couples two content types and silently resets stock); no reload (slower iteration). A dedicated command is the least surprising.

### D5. Converter parses the whole line

The converter reads `Settings/MobMerc.txt` line by line:

- `/` comments and blank lines are skipped.
- `#` starts a new merchant; the bracketed number in `# [0]` is a comment, so the section **order** is the slot.
- `MobName:` stores the byte-text name.
- `GenerateIndex:` stores the generator.
- `RenewTime:`/`RebornTime:` store seconds directly.
- `Item_<n>:` parses the **full** remainder: `index e0 v0 e1 v1 e2 v2 - stock`; the legacy `sscanf(str2, ...)` bug is not reproduced.
- More than 128 sections, data before the first section, duplicate item slots, negative values and missing `MobName`/`GenerateIndex` are rejected.
- Empty sections are reported as defaulted and skipped.

The verifier runs the legacy reader (after correcting the parser path) and compares `pMobMerc` field by field, including `Active`, timers, item slots and stock.

### D6. Referential validation

`content-pack lint` checks:

- generator exists in `spawns` and is unique;
- `mob_name` exists in the `npc` namespace (warning only, because the runtime links by generator);
- item indices and effect bytes are in range;
- item slots and stock are in range;
- merchant slots and generators are unique.

### D7. Cleanup boundary

This change deliberately does not remove the `MobMerc` feature, and it does not touch the B1/B2 artifact generators. The separate dead-code change will remove only the genuinely unused paths (`Regions`/`Drop`/`LevelList`, empty stubs, etc.) and will keep `UI/strdef.bin` and `InitItem.bin` generation until `content-pack build --client` can produce them.

## Risks / Trade-offs

- **Timer semantics change** → documented migration note; the feature never worked, so there is no reliable legacy runtime to preserve.
- **`STRUCT_MERC` layout** → adding `Active` is in-memory only; no packet or file ABI uses the struct.
- **Stock resets on restart/reload** → the legacy stock was memory-only; document that stock is not durable.
- **Mob name mismatch** → runtime uses `GenerateIndex`; `mob_name` is metadata, so a mismatch is a lint warning rather than a boot failure.
- **Multiple merchants per generator** → rejected to avoid first-match ambiguity.
- **Example file oddities** → capital `Item_0`, `# [0]` brackets and `//` comments are covered by fixtures.

## Migration Plan

1. Add `PackId::Merchants`, the snapshot model and required set.
2. Add the schema/parser/serializer and the converter for `Settings/MobMerc.txt`, including the full item line.
3. Apply the pack to `pMobMerc` with `Active` and wire startup.
4. Fix `GenerateMob`, the timer and `_MSG_Buy`; add the `reloadmobmerchant` command.
5. Add the verifier/lint checks and the example-file fixture.
6. Update `docs/operations.md`, the runtime tree and the smoke tests.
7. Cut over: `content-pack migrate`, `content-pack lint`, `--check-content`, then start TMSrv. Rollback is the previous binary plus the untouched legacy tree.
