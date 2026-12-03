# Tasks

## 1. Artifact writers

- [ ] 1.1 Add `WriteMessageArtifact` to `Code/content/ClientArtifacts.{h,cpp}`: XOR `0x5A`, write `MAX_STRING * 128` bytes, append `BASE_GetSum`.
- [ ] 1.2 Add `WriteInitItemArtifact`: XOR `0xFF`, write exactly `sizeof(STRUCT_INITITEM) * MAX_INITITEM` bytes with no trailer.
- [ ] 1.3 Extend `WriteClientArtifacts` to build the message and initial-item arrays from `snapshot.messages`/`snapshot.init_items` and write `UI/strdef.bin` and `InitItem.bin` under the output directory.
- [ ] 1.4 Keep `BASE_GetSum` available for the message checksum; do not remove it in this change.

## 2. CLI and output

- [ ] 2.1 Update `content-pack build --client` help/status text to list all six artifacts.
- [ ] 2.2 Verify the output layout: four existing root files, `UI/strdef.bin`, and `InitItem.bin`.
- [ ] 2.3 Verify a second build over the same output is byte-identical.

## 3. Tests

- [ ] 3.1 Add a test that builds a fixture with messages and initial items and checks exact sizes and XOR bytes.
- [ ] 3.2 Add a test that compares `UI/strdef.bin` with the legacy writer output, including the 32-bit checksum trailer.
- [ ] 3.3 Add a test that verifies `InitItem.bin` has no trailing salt/checksum.
- [ ] 3.4 Keep the existing item/skill artifact and salt tests passing.

## 4. Documentation and verification

- [ ] 4.1 Update `docs/operations.md` with the six client artifacts and the `content-pack build --client` invocation.
- [ ] 4.2 Note that the message and initial-item formats have no salt and are not covered by `client.toml`.
- [ ] 4.3 Run both preset builds, the content tests and a real `content-pack build --client` against the fixture; verify every artifact exists and the two new files match the legacy tree.
- [ ] 4.4 Leave `BASE_WriteMessageBin`/`ReadMessageBin`/`WriteInitItem`/`ReadInitItem` in place; their removal belongs to `remove-dead-file-loaders`.

## Workflow follow-up

- Archive after review.
- The cleanup change depends on this one for the two `.bin` readers/writers.
