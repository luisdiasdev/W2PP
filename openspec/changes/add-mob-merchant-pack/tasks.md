# Tasks

## 1. Merchant model and pack

- [ ] 1.1 Add `Merchants` to `PackId`, `kPackOrder`, `Snapshot` and `RequiredFor` (TMSrv only), plus the merchant/item structs; verify a manifest with the pack loads and an omitted required pack fails TMSrv startup.
- [ ] 1.2 Add the `merchants` schema parser and serializer with slot/generator uniqueness, seconds, sparse item slots and stock bounds; verify valid, duplicate slot, duplicate generator, missing generator, bad item slot and negative stock cases.
- [ ] 1.3 Add deterministic serialization and manifest hashing for `merchants.toml`; verify two migrations of the same fixture are byte-identical.

## 2. Converter, lint and verifier

- [ ] 2.1 Add the converter for `Settings/MobMerc.txt`, parsing the full `Item_n:` line, section order, comments and the 128-section cap; verify the example `Merc_Zakum` record becomes slot 0, generator 6500, item 5338 effects and stock 5.
- [ ] 2.2 Add lint checks for generator existence/uniqueness, mob-name warning, item ranges and stock; verify each failure is reported with the merchant slot.
- [ ] 2.3 Extend the verifier to compare `pMobMerc` fields including `Active`, timers, carry and stock against the corrected legacy reader; verify a corrupted stock value is reported.

## 3. Startup apply

- [ ] 3.1 Add `Active` to `STRUCT_MERC`, apply the merchant pack to `pMobMerc` and remove the old `ReadMobMerc`/`ParseMobMercString` paths; verify a booted server has the configured merchant active.
- [ ] 3.2 Confirm the apply happens before the timer and any `GenerateMob` call; verify a startup smoke test sees merchant carry on a generated mob.

## 4. Runtime fixes

- [ ] 4.1 Fix `GenerateMob` to copy carry from the first active matching merchant and remove the `index == 0` skip; verify a merchant on generator 0 works and unconfigured rows do nothing.
- [ ] 4.2 Fix `ProcessSecMinTimer` to skip inactive rows and apply renew/reborn independently in literal seconds; verify restock at 86400 and no `* 2`.
- [ ] 4.3 Fix `_MSG_Buy` to match only active merchants, check the stock slot and decrement it; verify a zero-stock purchase is refused and an unconfigured row cannot match.

## 5. Reload command

- [ ] 5.1 Add `reloadmobmerchant` with parse, generator-reference validation, temporary apply and atomic copy into `pMobMerc`; verify a good reload replaces the table and stock, and a bad reload keeps the old table.
- [ ] 5.2 Keep `reloadmob` spawn-only and document both commands; verify the console help and behavior.

## 6. Integration, docs and verification

- [ ] 6.1 Update the TMSrv smoke tree to generate `merchants.toml`; verify every registered CTest passes or skips as designed.
- [ ] 6.2 Update `docs/operations.md` with the `merchants.toml` layout, the seconds semantics change, the `reloadmobmerchant` command and the removal of `MobMerc.txt` from the runtime inputs; verify the documented commands against the fixture tree.
- [ ] 6.3 Run the full pass: both preset builds, unit tests, database integration tests, smoke tests, `--check-content`, `migrate` + `verify` and a merchant buy/restock smoke; verify no failures or unexpected skips.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived content spec and `docs/operations.md` agree.
- Keep the dead-code cleanup and client-artifact generation as separate changes.
