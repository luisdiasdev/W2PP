# Design

## Context

`Code/content/ClientArtifacts.cpp` already converts the pack snapshot into the legacy `STRUCT_ITEMLIST` and `STRUCT_SPELL` arrays and writes the item/skill binaries with a captured salt. `Code/Basedef.cpp` still contains the exact message and initial-item writers, but both are uncalled.

Legacy formats:

- Messages: `g_pMessageStringTable[MAX_STRING][128]`; XOR every byte with `0x5A`; write `MAX_STRING * 128` bytes; append the 32-bit `BASE_GetSum` result.
- Initial items: `g_pInitItem[MAX_INITITEM]` of `STRUCT_INITITEM`; XOR every byte with `0xFF`; write exactly `sizeof(STRUCT_INITITEM) * MAX_INITITEM` bytes. No checksum, no salt.

## Goals / Non-Goals

**Goals:**

- One `content-pack build --client` invocation produces every client binary.
- Byte-compatible legacy formats for the two new artifacts.
- Tests that fail on a size, XOR or checksum regression.

**Non-Goals:**

- Removing the dead server readers/writers (separate cleanup change).
- Changing `client.toml`; the message and initial-item formats have no salt.
- Generating any other legacy cache (`ExtraItem.bin`, `serverlist.bin`, `ItemCSum.h` semantics beyond the existing outputs).

## Decisions

### D1. Reuse the snapshot-to-legacy mapping

Add `WriteMessageArtifact` and `WriteInitItemArtifact` to `ClientArtifacts`. `WriteClientArtifacts` builds a local `char messages[MAX_STRING][128]` and `STRUCT_INITITEM initItems[MAX_INITITEM]` from `snapshot.messages` and `snapshot.init_items` using the same mapping as `content::ApplyMessages`/`ApplyInitItems`, then writes:

- `<output>/UI/strdef.bin`
- `<output>/InitItem.bin`

The local arrays keep the generator independent of the live legacy globals and reproducible in tests.

### D2. Keep the legacy byte formats literal

The new writers copy the exact loops from `BASE_WriteMessageBin`/`BASE_WriteInitItem`:

- Message XOR `0x5A`, then `BASE_GetSum` over the **XORed** buffer appended as an `int` (the legacy writer mutates the table in place before summing it).
- Initial-item XOR `0xFF`, no trailer.

`BASE_GetSum` is already used by `ClientArtifacts` for checksums; it stays available even if the dead server writer is removed later.

### D3. No new client salt

`client.toml` keeps `item.salt`/`skill.salt`. The legacy message and initial-item files had no trailing salt, so adding one would break the client parsers. The build warns only about the existing item/skill salts.

### D4. Output layout

`content-pack build --client --output <dir>` writes:

```
<dir>/ItemList.bin
<dir>/ItemCSum.h
<dir>/SkillData.bin
<dir>/SkillCSum.h
<dir>/UI/strdef.bin
<dir>/InitItem.bin
```

`WriteFile` already creates parent directories; `UI/` is created automatically.

## Risks / Trade-offs

- **Byte compatibility.** A wrong checksum period or XOR direction silently breaks the client. Tests compare against the legacy writer output for a fixture, not just sizes.
- **Message encoding.** The pack stores byte text; the generator writes the same bytes and does not re-encode. Existing byte-text tests cover the conversion.
- **No runtime feedback.** A client that needs these files must be updated from the generated output; the server no longer writes them.

## Migration Plan

1. Add the two writers and extend `WriteClientArtifacts`.
2. Add fixture tests for message/init bytes and salt-free output.
3. Run `content-pack build --client` on the sample pack and compare the two new files with a legacy tree.
4. Keep the dead server writers until the cleanup change is merged; then remove them.

## Impact

- `Code/content/ClientArtifacts.{h,cpp}`, `Code/tools/content_pack.cpp`, tests, docs.
- No packet, database or runtime content behavior changes.
