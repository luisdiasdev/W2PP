# Design

## Context

See `proposal.md` for the motivation. The constraints that shape the work:

- `CMakeLists.txt` gates the target with `check_cxx_source_compiles` probes for
  `_M_IX86`/`_M_X64` and `__i386__`/`__x86_64__`, then applies the i386 ABI
  emulation (`-malign-double`, `_TIME_BITS=64`, `_FILE_OFFSET_BITS=64`), the
  `W2PP_LINUX_I386_ABI` probe and a `-mno-align-double` source property for
  `tests/db/DbMain.cpp`. `W2PP_TARGET_WIN32_X86` also selects the default
  `W2PP_RELEASE_ROOT` (`../release`).
- `Code/AbiGuards.h` has no architecture conditionals: it pins the 12-byte
  header and the 7808/816/536/1352/840-byte records with plain
  `static_assert`s that already pass on both x64 targets.
- `.github/workflows/ci.yml` drives eight matrix entries from four preset names
  plus a `triplet`/`arch` pair, and makes the multilib install and `-m32` probe
  conditional on `arch == 'i386'`. The `db: true` flag currently sits on the
  Linux i386 Debug entry.
- `tests/integration/*.ps1` default `-ExeDir` to `build\x86-debug\Debug`;
  `.vscode/tasks.json` and `.vscode/launch.json` reference `x86-*` presets and
  the `../release` tree.
- `../release/{TMSRV,DBSRV}/run` on this host is populated by earlier Windows
  x86 builds and is not tracked by git.

## Goals / Non-Goals

**Goals:**

- One build identity per host: Windows x64 and Linux x86_64, Debug and Release,
  with preset names that state platform and architecture.
- No configuration, script, doc or CI path can silently produce or expect a
  32-bit binary.
- The frozen Win32 x86 record/wire layout stays enforced on both x64 targets.

**Non-Goals:**

- No C++ behavior change, no record or wire layout change, no schema or
  settings change.
- No packaging, cross-compilation or ARM support.
- No cleanup of generated reports under `docs/reports/`.

## Decisions

### Remove the targets outright instead of keeping a disabled x86 path

Alternative: keep the x86 branches behind an off-by-default
`W2PP_ENABLE_32BIT` switch.

Rejected: a dormant code path still has to be kept alive in presets, CI and
docs to be trustworthy, or it silently rots into something that configures but
does not build. The i386 emulation exists only to reproduce the Win32 x86
layout, and the x64 targets already prove that layout with static asserts; the
targets have no remaining purpose. Deleting them keeps configure diagnostics
honest: a Win32 or `-m32` toolchain fails instead of producing a binary the
project no longer supports.

### Platform-explicit preset names; keep the `linux-x64-*` names

`x64-debug`/`x64-release` become `windows-x64-debug`/`windows-x64-release`
(build trees `build/windows-x64-<config>`). The Linux presets already name their
platform and stay `linux-x64-debug`/`linux-x64-release`
(`build/linux-x64-<config>`), so operators keep muscle memory and only the
Windows names move. Renaming everything to `windows-x86_64-*`/`linux-x86_64-*`
was rejected: it churns Linux CI keys and docs for no added precision, since
`x64` is unambiguous on both hosts.

### Leave `Code/AbiGuards.h` untouched

The guards are layout-only and architecture-agnostic; they keep asserting the
historical Win32 x86 sizes and offsets on LLP64 and LP64. Removing the 32-bit
targets therefore *strengthens* the contract rather than relaxing it: two
independent data models still have to reproduce the old bytes. No
`AbiGuards.h` edit is expected, which keeps the change out of the riskiest
part of the repository.

### Delete the i386 emulation, keep the 64-bit `time_t` probe

The `-malign-double`/`_TIME_BITS` block, the `W2PP_LINUX_I386_ABI` check, the
`x86-linux` triplet overlay and the `-mno-align-double` property on
`tests/db/DbMain.cpp` all exist only because i386 System V defaults differ from
Win32 x86. With i386 gone they are dead weight, so they are removed together
with their comments. The `sizeof(time_t) == 8` assertion stays for Linux x86_64
because the persisted records depend on it.

### `W2PP_RELEASE_ROOT` becomes empty by default everywhere

The `W2PP_TARGET_WIN32_X86` branch that defaults the root to `../release` is
deleted, so `W2PP_RELEASE_ROOT` defaults to empty for all four presets and the
post-build copy runs only when an operator passes an explicit path. This is a
deliberate behavior change (it previously auto-copied for Win32 x86): keeping
the auto-copy would silently overwrite the existing x86-populated
`../release` tree with x64 binaries on the first build. The copy helper
(`cmake/copy_to_release.cmake`) and its PDB handling are unchanged.

### CI keeps its shape, loses the 32-bit dimensions

The matrix keeps one entry per preset with `fail-fast: false`, but the `arch`
and `triplet`-conditional logic for multilib disappears: the Linux prerequisite
step installs Ninja only, and the `-m32` probe is deleted. `db: true` moves to
the `linux-x64-debug` entry; the DB log upload, cache keying by triplet and the
docs-only classification job are unchanged. The `triplet` field stays in the
matrix because the vcpkg archive cache key is derived from it.

### Keep `tomlplusplus` header-only

The header-only rule existed to avoid mixing the vcpkg static library's plain
i386 ABI with `-malign-double`. That reason disappears with i386, but the
project invariant, the CMake target and `TOML_HEADER_ONLY=1` stay as they are.
Reverting to the linked library is a separate, riskier change with no benefit
for this one; doing it here would obscure the target removal.

### Tooling and docs move with the targets

`.vscode` tasks/launch configurations, the PowerShell harness `-ExeDir`
fallbacks, `README.md`, `docs/operations.md`, `docs/platform-abstractions.md`
and `AGENTS.md` are updated in the same change, because a stale
`build\x86-debug` fallback or a documented `x86-debug` command is the most
likely way this removal breaks someone's workflow. Generated reports under
`docs/reports/` stay frozen as historical snapshots.

### Spec surgery replaces requirements whose scenarios asserted x86 parity

`build/cmake-vcpkg` requirements that listed "the Windows x86/Linux i386
presets remain available" cannot be edited scenario-by-scenario: a MODIFIED
block must carry every surviving scenario. Those requirements are retired with
`REMOVED` (reason and migration filled in) and restated as `ADDED`
requirements scoped to the x64 matrix, while requirements that only gain or
lose target names in their description stay `MODIFIED`.

## Risks / Trade-offs

- **[Stale build trees and stale local scripts]** Developers with
  `build/x86-*` or `build/linux-x86-*` directories keep old binaries that no
  preset refreshes anymore → Mitigation: README and `docs/operations.md`
  state that those trees are stale; the build tree names change visibly for
  Windows.
- **[Loss of 32-bit coverage hides a pointer-width assumption]** A construct
  that only ever compiled on 32-bit could now be untested → Mitigation:
  `Code/AbiGuards.h`, the codec fixture replay and the pointer-to-int scan in
  `tests/tools/check_platform_dependencies.*` remain mandatory gates on both
  x64 targets.
- **[Release-tree workflow breaks silently]** A developer expecting
  `../release` to refresh after a build finds old binaries → Mitigation:
  `-DW2PP_RELEASE_ROOT=<path>` is documented in README, operations and the
  `.vscode` launch comments; the new spec requirement makes the default
  explicit and testable.
- **[Missed x86 reference outside the sweep]** Docs, scripts or workflow
  snippets may still mention a removed preset → Mitigation: a repository-wide
  search for the removed preset names, triplets, `-m32`, `malign-double` and
  `Win32 x86` is part of the verification tasks.
- **[CI-only failure after rename]** A renamed preset with an unchanged
  `--preset` reference fails on the first PR → Mitigation: the CI matrix and
  the documented local commands are updated together and validated by a
  manual `workflow_dispatch` run on the branch.
- **[`README`/`AGENTS.md` drift]** The repository guide still describes four
  targets → Mitigation: `AGENTS.md` is part of the same task group as the
  docs and is checked by searching for the removed target names.

## Migration Plan

1. Merge the change; CI runs four jobs (Windows x64 and Linux x86_64, Debug and
   Release).
2. Locally, delete `build/x86-*` and `build/linux-x86-*` trees and configure
   `windows-x64-debug`/`windows-x64-release` or
   `linux-x64-debug`/`linux-x64-release`.
3. When a release tree is wanted, pass `-DW2PP_RELEASE_ROOT=<path>`; the
   existing `../release` tree stays as-is unless that path points at it.
4. Rollback is a straight `git revert`: no schema, data or wire change needs
   undoing, and the removed presets come back with the reverted CMake files.

## Open Questions

- Whether to link `tomlplusplus` from vcpkg again now that the i386 alignment
  conflict is gone. Deferrable: it changes no spec requirement, no behavior and
  no task in this change.
