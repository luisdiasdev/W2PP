# Design

## Context

See `proposal.md` — Why. The current tree builds Windows x86 and Linux i386
through CMake + vcpkg, runs headless on asio, and keeps project sources free of
Windows headers and Winsock calls. The Linux i386 port already delivered the
executable-path lookup, `localtime_r`, Windows-only path-case folding,
forward-slash log paths and the removal of the remaining MSVC CRT calls.

The remaining work is concentrated in four places: the 32-bit-only configure
gate, the two `long` fields that change the persisted layout under LP64, five
pointer-to-int casts that GCC rejects on x86_64 and MSVC truncates on x64, and
one pointer-sized packet length. The measurements and compile probes behind
these statements are recorded in
`docs/reports/x64-build-readiness-2026-11-28.md`. That report predates the
decision to add Windows x64, so its Linux x64 plan is narrower than this
design, but its Windows x64 and Linux x64 findings remain the evidence base.

Constraints carried into this design:

- The closed-source client depends on the 12-byte header, the
  keyword/transform/checksum scheme and the 196-byte billing records; none of
  that may change.
- Account, character, capsule and selected-character records must stay
  byte-identical to the existing files on every target.
- The existing Windows x86 and Linux i386 presets, tests and operator behavior
  must keep working.
- The supported targets are Windows x86, Windows x64, Linux i386 and Linux
  x86_64. ARM/ARM64, macOS and BSD remain unsupported.
- The `migrate-win32-to-asio` change is already archived, so its capability
  specs are the base for this change.

## Goals / Non-Goals

**Goals:**

- Configure, build, link, test and run both servers natively on Windows x64 and
  Linux x86_64 with the pinned vcpkg manifest.
- Keep the wire format, on-disk formats, ports and existing Windows x86/Linux
  i386 behavior unchanged.
- Remove the pointer-width assumptions that are latent on Windows x64 and hard
  errors on Linux x64.
- Prove both x64 targets through the existing unit tests, ABI guards, Windows
  harnesses and POSIX smoke test, and keep the expanded matrix in hosted CI.
- Make the repository guide (`AGENTS.md`) describe the four-target matrix so it
  no longer forbids the change.

**Non-Goals:**

- Windows-on-ARM, ARM64 Linux, macOS, BSD or non-x86 Linux.
- Cross-compiling Windows or Linux binaries from the other host.
- Container images, systemd units or packaging.
- Changing gameplay, protocol, persistence or the encoding of runtime data
  files.
- Reworking the Windows build layout or renaming the existing presets.
- Retiring the existing Windows x86 or Linux i386 targets as part of this
  change.

## Decisions

### D1 — Supported target matrix: Windows x86/x64 + Linux i386/x86_64

Keep the Windows `x86-debug`/`x86-release` presets on the Win32 x86 ABI and the
existing `linux-x86-debug`/`linux-x86-release` presets. Add
`x64-debug`/`x64-release` for Windows x64 and
`linux-x64-debug`/`linux-x64-release` for Linux x86_64. Reject other platforms
and architectures at configure time with a clear diagnostic.

Alternatives considered:

- **Linux x64 only**: rejected; the Windows x64 blockers (pointer truncation,
  `sizeof(pointer)`, release-tree collision) are the same family of defects and
  are better fixed and verified in one change.
- **Windows x64 only**: rejected; Linux x64 is the deployment target that
  motivated the original change.
- **Replace Linux i386 with x86_64**: rejected; the existing i386 target and
  its multilib CI job are already supported and act as the Win32-layout canary.
- **Rename the existing presets** to `win-x86-*`: rejected because the README,
  tests and completed change already reference the current names.

### D2 — Fixed-width record fields instead of pointer-width ABI

The only bare `long` fields inside the guarded records are
`STRUCT_MOB::LearnedSkill` and the same field in the nested `SaveCelestial`
block of `STRUCT_MOBEXTRA`. Replace both with `std::int32_t` and update the two
`static_cast<long>` casts in `Code/storage/RecordCodec.cpp`.

The four data models behave as follows:

| Target | Data model | `sizeof(long)` | `sizeof(void *)` | Record layout |
|---|---|---:|---:|---|
| Windows x86 | ILP32 | 4 | 4 | Baseline |
| Windows x64 | LLP64 | 4 | 8 | Already matches; still uses the fixed-width field |
| Linux i386 | ILP32 | 4 | 4 | Matches with `-malign-double`/`_TIME_BITS=64` |
| Linux x86_64 | LP64 | 8 | 8 | Matches only after the `long` fix |

A scratch Linux x64 build with only those two field changes restores every
guarded value exactly: `STRUCT_ACCOUNTFILE` 7808, `STRUCT_MOB` 816,
`STRUCT_MOBEXTRA` 536, `STRUCT_CAPSULE` 1352, `STRUCT_SELCHAR` 840, with
`Char` at 224, `Cargo` at 3488, `mobExtra` at 5608 and `capsule.extra` at 816.
The same change is byte-identical on Windows x86/x64 because `long` and
`int32_t` have the same width and alignment there.

The ABI guards are the gate. `Code/storage/LegacyImporter.cpp` also compares
legacy file sizes against `sizeof(STRUCT_ACCOUNTFILE)` and
`sizeof(STRUCT_CAPSULE)`, so an unfixed LP64 build would reject real
7808/1352-byte files even if the build otherwise succeeded.

Alternatives considered:

- **Keep `long` and accept LLP64/LP64 differences**: rejected; it leaves one
  source layout that means two different things and breaks the Linux x64 files.
- **Remove the ABI asserts and accept x64 layouts**: rejected; it would break
  account/character compatibility.
- **Serialize records field-by-field**: rejected; changes the persistence
  design far beyond a platform port.

### D3 — Target-aware CMake and additive presets

- Replace the pointer-width-only gate with a compiler-target check:
  - Windows must define `_M_IX86` or `_M_X64` (MSVC/clang-cl). Reject
    `_M_ARM`, `_M_ARM64` and any other Windows architecture.
  - Linux must define `__i386__` or `__x86_64__`. Reject other Linux
    architectures, including 32-bit ARM, which would otherwise pass a
    pointer-width-only check.
  - The pointer width must match the detected architecture
    (`sizeof(void *) == 4` for i386, `8` for x64) so a mixed toolchain fails
    instead of producing a binary with the wrong record layout.
  - Other platforms fail with a message naming the supported targets.
- Apply `/W3 /permissive /Zc:strictStrings-`, the MSVC runtime selection and
  the Win32 preprocessor definitions only on Windows. Use the compiler default
  warning setup on GCC/Clang; do not enable `-Werror`.
- Scope the Linux i386 ABI block (`-malign-double`, `_TIME_BITS=64`,
  `_FILE_OFFSET_BITS=64`, the 32-bit pointer/time probe and the Catch2
  `-mno-align-double` workaround) to `CMAKE_SIZEOF_VOID_P EQUAL 4`. On x86_64
  the default alignment and 64-bit `time_t` already match; keep only the
  `sizeof(time_t) == 8` check and the `AbiGuards.h` assertions.
- Add the four presets:

| Preset | Host | Generator | Triplet | Notes |
|---|---|---|---|---|
| `x86-debug`/`x86-release` | Windows | VS 2022 Win32 | `x86-windows` | unchanged |
| `x64-debug`/`x64-release` | Windows | VS 2022 x64 | `x64-windows` | new |
| `linux-x86-debug`/`linux-x86-release` | Linux | Ninja | `x86-linux` + community overlay | unchanged, `-m32` |
| `linux-x64-debug`/`linux-x64-release` | Linux | Ninja | `x64-linux` | new, native |

- The manifest (`asio`, `catch2`, `libpq`, `tomlplusplus`) and pinned baseline
  are unchanged; all four triplets must resolve every dependency. `x64-linux`
  is in the standard triplet set, so no overlay is needed.
- Keep the release-tree copy safe: the Windows x86 default remains
  `../release`, but Windows x64 defaults to an empty `W2PP_RELEASE_ROOT` so an
  x64 build cannot overwrite the x86 servers and PDBs. An operator can still
  pass an explicit root to copy an x64 build into a prepared tree. Linux keeps
  its current opt-in behavior.

Alternatives considered:

- **Use `CMAKE_SIZEOF_VOID_P` alone**: rejected; it cannot distinguish i386
  from ARM32 or x86_64 from AArch64.
- **Make the Windows x64 release root `../release/x64` by default**: rejected;
  the new tree would lack the data files, so the binaries would not run until
  the tree is populated. Opt-in is less surprising and non-destructive.
- **Rename the existing presets**: rejected; see D1.

### D4 — Pointer-width portability

The five sites that cast a pointer to `int` and then dereference the result are:

| File | Line | Current form | Replacement |
|---|---:|---|---|
| `Code/Basedef.cpp` | 1387 | `(void*)(((int)&g_pGuildSub - 2) + 2 * Sub)` | `&g_pGuildSub[2 * Sub - 2]` |
| `Code/Basedef.cpp` | 1433 | same guild-sub expression | same |
| `Code/Basedef.cpp` | 4327 | `*(int*)((int)&ItemTemp[i] + 4)` | `ItemTemp[i] = Item[MaxBufferIndex]` |
| `Code/TMSrv/SendFunc.cpp` | 1399 | `*(int*)((int)&sm_sl.List[i] + 4)` | `sm_sl.List[i] = pMob[MobIndex].MOB.Carry[invpos]` |
| `Code/TMSrv/Server.cpp` | 7552 | `*(int*)((int)&pMob[conn].MOB.Carry[i] + 4)` | `pMob[conn].MOB.Carry[i] = Prize` |

`STRUCT_ITEM` is an 8-byte trivially copyable value, so the assignments copy
exactly the same bytes as the two `int` copies. The guild-sub reads use the
`unsigned char[8]` array directly instead of address arithmetic. The retired
`Code/DBSrv/CReadFiles.cpp` site was removed by the file-drop bridge retirement
(`80dce96`), so it is not part of this change.

`Code/TMSrv/_MSG_Action.cpp:272` and `:278` also pass `sizeof(m)` where `m` is
a `MSG_Action *`; use `sizeof(MSG_Action)` (52 bytes on every target) so the
frame size no longer changes with pointer width. This is a protocol-behavior
fix on x86 as well (it previously sent 4 bytes), so verify the emitted frame
shape, not just the compile.

Extend the existing platform-dependency checks
(`tests/tools/check_platform_dependencies.cmake` and `.ps1`) to reject
pointer-to-int casts such as `(int)&value`. The scan must stay narrow enough not
to flag ordinary integer conversions, and it must keep the existing masking of
comments and string/char literals. This is the regression gate: MSVC only warns
on x64, while GCC fails, so a source scan catches the pattern on both hosts.

`Code/TMSrv/ProcessSecMinTimer.cpp:165` has a `sprintf` format with four `%d`
specifiers and three arguments. Fix it while the portability pass is open; it is
not an x64 layout issue, but x64 varargs make the missing argument less
predictable.

The following work is already present in the tree from the Linux i386 port and
is verification-only for this change:

- `platform::ExecutablePath()` uses `_pgmptr` on Windows and
  `/proc/self/exe` on Linux.
- `localtime_s`/`localtime_r` are split by platform.
- `DirectoryIterator` folds case only on Windows.
- Log, day-log, chat-log and item-log paths use forward slashes.
- `<mbstring.h>` and `fopen_s` no longer appear in project sources.

Alternatives considered:

- **Use `-fpermissive` on GCC**: rejected; it hides the pointer truncation
  instead of fixing it and would leave a runtime corruption on Windows x64.
- **Keep the manual two-`int` copies and cast through `intptr_t`**: workable
  but noisier than a direct `STRUCT_ITEM` assignment.
- **Detect every `sizeof(pointer)` misuse statically**: not practical with the
  current text-based check; the known action-handler site is fixed directly.

### D5 — Windows x64 runtime and release tree

No new host subsystem is needed. The existing PowerShell harnesses
(`dbsrv_loopback.ps1`, `tmsrv_smoke.ps1`, the DB smoke/paths scripts and the
guild restart script) receive `-ExeDir` and `-CommonDir` from CMake, so they run
against the x64 binaries without source changes. The x64 build produces its own
PDBs in the build tree.

The release-tree copy is the only Windows x64 behavioral difference: the x86
default stays `../release`, and x64 defaults to no copy. This avoids overwriting
the x86 binaries and symbols while keeping the legacy workflow intact. The
`.vscode` launch configurations remain x86/release-tree oriented; x64
developers run from the build tree or pass an explicit `W2PP_RELEASE_ROOT`.

MSVC x64 also reports C4267 (`size_t` to `int`) warnings at about 25 sites.
They are not layout or pointer-width blockers and the build does not use
`/WX`; leave them as warnings and keep the acceptance criterion focused on
pointer-truncation diagnostics (C4311/C4312/C4302).

### D6 — Linux x86_64 runtime and console

`host::Runtime` already registers SIGINT and SIGTERM,
`platform::StandardInputIsTerminal()` has an `isatty` branch, and the console
thread already honors `W2PP_FORCE_CONSOLE`. The x64 work is verification: a TTY
starts the console, a pipe with the force-console flag feeds commands, and
Ctrl+C/SIGTERM take the same graceful shutdown path as `quit`.

The existing `tests/integration/posix_smoke.sh` covers the temporary runtime
tree, the init handshake, an oversized frame, `quit` and SIGINT. Add SIGTERM
alongside SIGINT so both termination paths are exercised on x86_64.

### D7 — Test strategy

- Unit tests (`w2pp_tests`) run unchanged through CTest on all four targets.
- Windows keeps its PowerShell integration harnesses; they run under both
  `x86-*` and `x64-*` presets.
- Linux keeps `posix-smoke`, registered under `if(UNIX)`. It needs PostgreSQL
  and returns CTest's skip code 77 unless `W2PP_PG_*` is set, so local runs go
  through `tests/db/run_db_tests.sh` (or an equivalent environment).
- `tests/storage/RecordCodecTests.cpp` includes `AbiGuards.h`, so the
  record-size contract is exercised by the test binary on every target.
- The codec fixture replay and a record round-trip confirm the 12-byte header
  and the 7808/816/536/1352/840-byte records on all four targets.
- The PostgreSQL integration suite stays on the Linux i386 Debug job, which
  already owns the Compose lifecycle; the x64 jobs run the non-integration
  gate only.
- The integration harnesses migrate their content from the legacy fixture,
  which does not keep the 16 MiB heightmap and 1 MiB attribute map sidecars the
  game server's required `maps` pack needs. Rather than commit those binaries,
  `tests/fixtures/content/prepare_legacy_source.{ps1,sh}` copies the fixture to
  a throwaway directory and generates zeroed sidecars of the sizes
  `Code/content/Types.h` validates; the six harnesses migrate from that tree.
  This keeps the repository small and lets `tmsrv-smoke`, `posix-smoke` and
  `guild-state-restart` boot TMSrv on every target.

### D8 — Hosted CI x64 jobs

Extend the existing `.github/workflows/ci.yml` matrix with four entries:
`x64-debug`/`x64-release` on `windows-2022` with `x64-windows`, and
`linux-x64-debug`/`linux-x64-release` on `ubuntu-24.04` with `x64-linux`.
Keep the four Windows x86 and Linux i386 jobs and `fail-fast: false`, for eight
jobs total.

The Linux prerequisite step becomes architecture-aware: i386 jobs install
`gcc-multilib`, `g++-multilib` and `libc6-dev-i386` plus `ninja-build` and run
the 32-bit probe; x64 jobs install only `ninja-build` and use the runner's
native compiler. The vcpkg archive cache key already includes the triplet, so
the x86 and x64 jobs do not share incompatible binaries. The PostgreSQL step
stays on the Linux i386 Debug job.

### D9 — Documentation and repository guide

- README: the four-target matrix, Windows x64 and Linux x86_64 prerequisites,
  presets, build/test/run commands, the eight-job CI table, and the release-tree
  copy policy.
- `docs/operations.md`: x64 runtime trees, console commands,
  `W2PP_FORCE_CONSOLE`, signal shutdown and exit codes.
- `docs/platform-abstractions.md`: fixed-width ABI rule, pointer-width rule,
  Linux executable path, path-case rules and source-encoding policy.
- `AGENTS.md`: supported targets, the replaced “32-bit x86 only” invariant, the
  x64 build/test commands, binary paths, the eight-job CI matrix, the known
  repo state and the definition of done.

## Risks / Trade-offs

- **Missed LP64- or LLP64-sensitive field** → the existing `static_assert`s are
  the gate; run `AbiGuards.h` and the codec round-trip on all four targets.
- **Windows x64 silent truncation** → fix all five pointer sites and add the
  `(int)&` static check; do not rely on MSVC warnings.
- **Release-tree clobbering** → x64 copy is opt-in; the x86 default and the
  `.vscode` launch paths are unchanged.
- **x64 link differs from the compile probe** → resolve the `x64-windows` and
  `x64-linux` packages with vcpkg and link `libpq_probe`, `bcrypt_probe`, both
  servers and `w2pp_tests` before declaring either target supported.
- **Legacy GCC/MSVC warnings** → keep the existing warning policy and do not
  enable `-Werror`/`/WX`; fix errors and the new pointer-width diagnostics.
- **`sizeof(MSG_Action)` changes an x86 frame** → verify the emitted action
  frame size and the client-visible behavior; keep the existing 52-byte
  `_MSG_Action3` path as the reference.
- **CP949 comments** → GCC 13 accepts the existing `Code/ItemEffect.h`
  comments; verify the build and do not transcode runtime content files.
- **CI matrix cost and cache misses** → keep the jobs independent, key the
  vcpkg cache by triplet and keep `fail-fast: false`.
- **Integration test flakiness** → reuse the existing temporary-tree, timeout
  and cleanup logic in `posix_smoke.sh`; add SIGTERM to the same structure.

## Migration Plan

Phases leave the tree buildable on Windows x86 and Linux i386 at every gate:

1. **Build scaffolding**: target-aware CMake, the four x64 presets, the
   `x64-windows`/`x64-linux` triplets and the release-tree policy; configure
   and build the current sources on both x64 targets to confirm the remaining
   blockers.
2. **ABI and portability**: fixed-width `LearnedSkill` fields, `RecordCodec`
   casts, the five pointer-to-int fixes, `sizeof(MSG_Action)`, the `sprintf`
   cleanup and the static-check extension.
3. **x64 runtime and tests**: link all targets on Windows x64 and Linux x64,
   run the unit tests and Windows harnesses on x64, extend `posix_smoke.sh`
   with SIGTERM and run it under the Linux x64 preset.
4. **CI, docs and guide**: add the four x64 jobs, update the matrix, the
   documentation and `AGENTS.md`.
5. **Verification**: Windows x86/x64 and Linux i386/x64 Debug/Release builds
   and tests; ABI/codec round-trip on all four targets.

**Rollback:** revert the branch. Existing Windows x86 and Linux i386 presets and
runtime behavior are unchanged, no data or wire format changes are involved,
and the previous targets remain available throughout.

## Open Questions

- Whether to add Windows x64 `.vscode` launch configurations is deferred; the
  existing launch paths stay on the x86 release tree, and x64 can run from the
  build tree.
- Whether to retire Linux i386 after the x64 targets are established is out of
  scope; this change keeps all four targets.
