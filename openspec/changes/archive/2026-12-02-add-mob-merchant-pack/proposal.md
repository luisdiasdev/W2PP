# Proposal

## Why

The MobMerchant feature has never worked: `ReadMobMerc` has no callers, `ParseMobMercString` parses only the first token after `Item_n:` so effects and stock stay zero, and three runtime paths use `GenerateIndex == 0` as an “unconfigured” sentinel even though zero is a valid spawn generator. The example tree already has a real `Settings/MobMerc.txt` (`Merc_Zakum`, generator 6500, one stocked item), so the content exists but is never loaded.

B1–B3 replaced the surrounding content with packs; merchants are the last dormant content feature. This change makes them a first-class TMSrv pack and fixes the three runtime bugs instead of deleting the feature.

## What Changes

- Add the `merchants` pack for TMSrv: slot `0..127`, mob name, spawn generator index, renew/reborn seconds, and sparse item slots `0..63` with stock.
- Add `PackId::Merchants`, the snapshot vector and the TMSrv required set; extend the manifest, deterministic serializer and `content-pack` migrate/lint/check paths.
- Convert `Settings/MobMerc.txt` with a parser that reads the **whole** `Item_n:` line and preserves the section order; reject data before the first section and more than 128 sections.
- Interpret `RenewTime`/`RebornTime` as seconds directly. The legacy `* 2` is removed; the pack is the source of truth and `86400` means one day.
- Apply the pack to `pMobMerc` at startup and add an explicit `Active` flag. Zero becomes a valid generator index.
- Fix `GenerateMob` (merchant carry copy), `ProcessSecMinTimer` (restock/reborn) and `_MSG_Buy` (stock check/decrement) to test `Active` and the configured generator, not `GenerateIndex == 0`.
- Add a `reloadmobmerchant` console command; `reloadmob` remains spawn-only. A failed merchant reload keeps the previous table.
- **BREAKING** — `Settings/MobMerc.txt` is no longer read at runtime; a manifest without `merchants` fails TMSrv startup.

Out of scope: the dead-code cleanup (separate change), client artifact generation for messages/`InitItem.bin`, and any database catalog work. `MobMerc` is deliberately **not** removed.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `content/content-pack`: adds the merchant pack, its runtime behavior, reload command and converter/verifier coverage.

## Impact

- New: `Code/content/MerchantPack.*` (or the equivalent parser/apply section in the existing pack files), `tests/content/` additions.
- Changed: `Code/content/{Types,Packs,Serialize,Convert,LegacyApply,ContentRuntime}.*`, `Code/TMSrv/ContentApply.cpp`, `Code/TMSrv/Server.cpp` (`GenerateMob`), `Code/TMSrv/ProcessSecMinTimer.cpp`, `Code/TMSrv/_MSG_Buy.cpp`, `Code/TMSrv/CReadFiles.*` (remove old loader), `Code/TMSrv/App.cpp` (reload command), `Code/Basedef.h` (`STRUCT_MERC::Active`), `Code/TMSrv/Server.h`, `CMakeLists.txt` if a new unit is added.
- Docs: `docs/operations.md` runtime tree, content packs, reload commands.
- Operator impact: run `content-pack migrate` once to add `merchants.toml`; the legacy tree stays available for rollback.
