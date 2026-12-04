# Proposal

## Why

`content-pack build --client` currently writes `ItemList.bin`, `SkillData.bin`, `ItemCSum.h` and `SkillCSum.h`. The other two client-visible binaries are still produced only by the legacy server helpers:

- `BASE_WriteMessageBin` writes `UI/strdef.bin` (`MAX_STRING * 128` bytes XOR `0x5A` plus a `BASE_GetSum` trailer).
- `BASE_WriteInitItem` writes `InitItem.bin` (`STRUCT_INITITEM * MAX_INITITEM` bytes XOR `0xFF`).

Both helpers have no callers, so the artifacts are no longer generated at all, while the dead readers remain in the server. Moving the generation into `content-pack build --client` gives the build the same coverage as the item and skill artifacts and is the prerequisite for deleting the dead server helpers.

## What Changes

- Extend `content-pack build --client` to generate `UI/strdef.bin` from `messages.toml` and `InitItem.bin` from `init_items.toml`.
- Reproduce the legacy formats exactly:
  - `UI/strdef.bin`: `MAX_STRING * 128` bytes XOR `0x5A`, followed by the 32-bit `BASE_GetSum` checksum.
  - `InitItem.bin`: `STRUCT_INITITEM * MAX_INITITEM` bytes XOR `0xFF`, no trailer and no salt.
- Keep the existing `ItemList.bin`/`SkillData.bin` outputs and their `ItemCSum.h`/`SkillCSum.h` checksum headers.
- Add tests that generate all client artifacts from a fixture and compare the message/init-item bytes with the legacy writer output.
- Document the six generated artifacts.

Out of scope: deleting `BASE_WriteMessageBin`/`ReadMessageBin`/`WriteInitItem`/`ReadInitItem`. Those removals happen in the dead-file-loader cleanup after this change is merged.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `content/content-pack`: the client artifact requirement now covers the message and initial-item binaries.

## Impact

- Changed: `Code/content/ClientArtifacts.{h,cpp}`, `Code/tools/content_pack.cpp` (output list/help), tests under `tests/content/`, `docs/operations.md`.
- No runtime server behavior changes; the dead server writers remain until the cleanup change.
- Operators run `content-pack build --client --content <pack> --output <dir>` to produce all client artifacts.
