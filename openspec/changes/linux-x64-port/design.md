# Design

## Context

See `proposal.md` — Why. The current tree already builds Windows x86 and Linux
i386 through CMake + vcpkg, runs headless on asio, and keeps project sources
free of Windows headers and Winsock calls. The Linux i386 port also delivered
the executable-path lookup, `localtime_r`, Windows-only path-case folding,
forward-slash log paths and the removal of the remaining MSVC CRT calls.

The remaining Linux x86_64 work is concentrated in four places: the
32-bit-only configure gate, the two `long` fields that change the persisted
record layout under LP64, six pointer-to-int casts that GCC rejects on x86_64,
and one pointer-sized packet length. The measurements and source-level probes
behind these statements are recorded in
`docs/reports/x64-build-readiness-2026-11-28.md`.

Constraints carried into this design:

- The closed-source client depends on the 12-byte header, the
  keyword/transform/checksum scheme and the 196-byte billing records; none of
  that may change.
- Account, character, capsule and selected-character records must stay
  byte-identical to the existing files.
- The existing Windows x86 and Linux i386 presets, tests and operator behavior
  must keep working.
- The supported Linux targets are i386 (existing) and x86_64 (new); Windows x64
  is not part of this change.
- The `migrate-win32-to-asio` change is already archived, so its capability
  specs are the base for this change.

## Goals / Non-Goals

**Goals:**

- Configure, build, link, test and run both servers natively on Linux x86_64
  with the pinned vcpkg manifest.
- Keep the wire format, on-disk formats, ports and existing Windows/Linux i386
  behavior unchanged.
- Remove the pointer-width assumptions that are latent on Windows x64 and hard
  errors on Linux x64.
- Prove the x64 build through the existing unit tests, ABI guards and POSIX
  smoke test, and keep the expanded matrix in hosted CI.

**Non-Goals:**

- Windows x64, macOS, BSD, Windows-on-ARM or non-x86 Linux.
- Cross-compiling Linux binaries from Windows.
- Container images, systemd units or packaging.
- Changing gameplay, protocol, persistence or the encoding of runtime data
  files.
- Reworking the Windows build layout or renaming the existing x86 presets.

## Decisions

### D1 — Supported target matrix: Windows x86 + Linux i386 + Linux x86_64

Keep the Windows `x86-debug`/`x86-release` presets on the Win32 x86 ABI and the
existing `linux-x86-debug`/`linux-x86-release` presets. Add
`linux-x64-debug`/`linux-x64-release` presets for x86_64 and reject other
platforms and architectures at configure time with a clear diagnostic.

Alternatives considered:

- **Replace Linux i386 with x86_64**: rejected; the existing i386 target and
  its multilib CI job are already supported and should not be dropped as part
  of this port.
- **Add Windows x64 at the same time**: rejected; it is a separate data model
  decision (LLP64 keeps `long` at 4 bytes) and a separate deployment target.
  The pointer-width fixes in this change also benefit it, but no Windows x64
  presets or verification are included here.
- **Rename the existing presets** to `win-x86-*`: rejected because the README,
  tests and completed change already reference the current names.

### D2 — Fixed-width record fields instead of pointer-width ABI

The only bare `long` fields inside the guarded records are
`STRUCT_MOB::LearnedSkill` and the same field in the nested `SaveCelestial`
block of `STRUCT_MOBEXTRA`. Replace both with `std::int32_t` and update the two
`static_cast<long>` casts in `Code/storage/RecordCodec.cpp`. `long long`
fields already have the same width on Win32, i386 and LP64.

A scratch Linux x64 build with only those two field changes restores every
guarded value exactly: `STRUCT_ACCOUNTFILE` 7808, `STRUCT_MOB` 816,
`STRUCT_MOBEXTRA` 536, `STRUCT_CAPSULE` 1352, `STRUCT_SELCHAR` 840, with
`Char` at 224, `Cargo` at 3488, `mobExtra` at 5608 and `capsule.extra` at 816.
The same change is byte-identical on Windows x86 because `long` and `int32_t`
have the same width and alignment there.

The ABI guards are the gate. `Code/storage/LegacyImporter.cpp` also compares
legacy file sizes against `sizeof(STRUCT_ACCOUNTFILE)` and
`sizeof(STRUCT_CAPSULE)`, so an unfixed LP64 build would reject real
7808/1352-byte files even if the build otherwise succeeded.

Alternatives considered:

- **Keep `long` and build Linux with `-m32`**: rejected; does not meet the
  selected x86_64 target.
- **Remove the ABI asserts and accept x64 layouts**: rejected; it would break
  account/character compatibility.
- **Serialize records field-by-field**: rejected; changes the persistence
  design far beyond a platform port.

### D3 — Platform-aware CMake, additive presets

- Replace the `if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)` gate and the
  `if(NOT WIN32)` platform check with an explicit target check:
  - Windows must be Win32 x86. Windows x64 and Windows-on-ARM fail configure.
  - Linux must be i386 (32-bit pointers) or x86_64 (64-bit pointers); other
    Linux architectures fail configure.
  - Other platforms fail with a message naming the supported targets.
- Apply `/W3 /permissive /Zc:strictStrings-` only to MSVC, keep
  `CMAKE_MSVC_RUNTIME_LIBRARY` only for MSVC, and keep the Windows preprocessor
  definitions scoped to Windows. Use the compiler default warning setup on
  GCC/Clang; do not enable `-Werror`.
- Scope the Linux i386 ABI block (`-malign-double`, `_TIME_BITS=64`,
  `_FILE_OFFSET_BITS=64`, the 32-bit pointer check and the Catch2
  `-mno-align-double` workaround) to `CMAKE_SIZEOF_VOID_P EQUAL 4`. On x86_64
  the default alignment and 64-bit `time_t` already match the Win32 layout;
  keep only the `sizeof(time_t) == 8` check and the `AbiGuards.h` assertions.
- Add `linux-x64-debug`/`linux-x64-release` configure, build and test presets
  with the Ninja generator and `VCPKG_TARGET_TRIPLET=x64-linux`,
  `VCPKG_MANIFEST_MODE=ON` and the existing vcpkg toolchain file. The
  `x64-linux` triplet is in the standard triplet set, so no community overlay
  is needed.
- The manifest (`asio`, `catch2`, `libpq`) and pinned baseline are unchanged;
  both Linux triplets must resolve all three.
- Keep the release-tree copy as it is: on Linux the default root is empty, so
  x64 builds stay in the build tree. The Windows x64 release-tree question is
  out of scope with Windows x64 itself.

### D4 — Pointer-width portability

The six sites that cast a pointer to `int` and then dereference the result are:

| File | Line | Current form | Replacement |
|---|---:|---|---|
| `Code/Basedef.cpp` | 1384 | `(void*)(((int)&g_pGuildSub - 2) + 2 * Sub)` | `&g_pGuildSub[2 * Sub - 2]` |
| `Code/Basedef.cpp` | 1430 | same guild-sub expression | same |
| `Code/Basedef.cpp` | 4545 | `*(int*)((int)&ItemTemp[i] + 4)` | `ItemTemp[i] = Item[MaxBufferIndex]` |
| `Code/DBSrv/CReadFiles.cpp` | 292 | `*(int*)((int)&file.Cargo[Pos] + 4)` | `file.Cargo[Pos] = tempsour` |
| `Code/TMSrv/SendFunc.cpp` | 1399 | `*(int*)((int)&sm_sl.List[i] + 4)` | `sm_sl.List[i] = pMob[MobIndex].MOB.Carry[invpos]` |
| `Code/TMSrv/Server.cpp` | 7796 | `*(int*)((int)&pMob[conn].MOB.Carry[i] + 4)` | `pMob[conn].MOB.Carry[i] = Prize` |

`STRUCT_ITEM` is an 8-byte trivially copyable value, so the assignments copy
exactly the same bytes as the two `int` copies. The guild-sub reads use the
byte array directly instead of address arithmetic.

`Code/TMSrv/_MSG_Action.cpp:272` and `:278` also pass `sizeof(m)` where `m` is
a `MSG_Action *`; use `sizeof(MSG_Action)` (52 bytes) so the frame size no
longer changes with pointer width.

Extend the existing platform-dependency checks
(`tests/tools/check_platform_dependencies.cmake` and `.ps1`) to reject
pointer-to-int casts such as `(int)&value`. This is the regression gate: MSVC
only warns, while GCC fails, so a source scan catches the pattern on both
hosts. Keep the existing masking of comments and literals.

`Code/TMSrv/ProcessSecMinTimer.cpp:165` has a `sprintf` format with four `%d`
specifiers and three arguments. Fix it while the portability pass is open; it
is not an x64 layout issue, but x64 varargs make the missing argument less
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

### D5 — Runtime paths and host behavior

No new host subsystem is needed. `host::Runtime` already registers SIGINT and
SIGTERM, `platform::StandardInputIsTerminal()` has an `isatty` branch, and the
console thread already honors `W2PP_FORCE_CONSOLE`. The x64 work is
verification: a TTY starts the console, a pipe with the force-console flag
feeds commands, and Ctrl+C/SIGTERM take the same graceful shutdown path as
`quit`. Windows console behavior is untouched.

The existing `tests/integration/posix_smoke.sh` already covers the temporary
runtime tree, the init handshake, `quit` and SIGINT. Add SIGTERM alongside
SIGINT so the runtime's termination path is exercised on x64.

### D6 — Linux test strategy

- Unit tests (`w2pp_tests`) run unchanged through CTest on each target.
- Windows keeps its PowerShell integration harnesses.
- Linux keeps `posix-smoke`, registered under `if(UNIX)`. It needs PostgreSQL
  and returns CTest's skip code 77 unless `W2PP_PG_*` is set, so local runs go
  through `tests/db/run_db_tests.sh` (or an equivalent environment).
- The x64 preset runs the same non-integration CTest gate as x86/i386; run
  `posix-smoke` locally through that Compose runner so it does not silently
  report as skipped.
- `tests/storage/RecordCodecTests.cpp` already includes `AbiGuards.h`, so the
  record-size contract is exercised by the test binary.
- The codec fixture replay and a record round-trip confirm the 12-byte header
  and the 7808/816/536/1352/840-byte records.

### D7 — Hosted CI x64 jobs

Extend the existing `.github/workflows/ci.yml` matrix with two entries:
`linux-x64-debug` and `linux-x64-release`, both on `ubuntu-24.04` with the
`x64-linux` triplet. Keep the four Windows x86 and Linux i386 jobs and
`fail-fast: false`.

The Linux prerequisite step becomes conditional: i386 jobs install
`gcc-multilib`, `g++-multilib` and `libc6-dev-i386`; x64 jobs install only
`ninja-build` (the native compiler is already on the runner). Every Linux job
still runs the 32-bit probe only when it is an i386 job. The vcpkg archive
cache key already includes the triplet, so the x64 and i386 jobs do not share
incompatible binaries.

The jobs keep the existing non-integration test gate (`ctest -LE integration`)
and publish no artifacts.

### D8 — Documentation

- README: Linux x86_64 prerequisites, presets, build/test/run commands, the
  expanded matrix, and the explicit note that Windows x64 is not supported.
- `docs/operations.md`: Linux x64 runtime tree, console commands,
  `W2PP_FORCE_CONSOLE`, signal shutdown and exit codes.
- `docs/platform-abstractions.md`: fixed-width ABI rule, pointer-width rule,
  Linux executable path, path-case rules and source-encoding policy.
- `.github/workflows/ci.yml`: the matrix table and reproduction commands in the
  README must name all six jobs.

## Risks / Trade-offs

- **Missed LP64-sensitive field** → the existing `static_assert`s are the gate;
  the scratch validation already confirms the two `long` fields are the only
  layout-sensitive ones. Run the guards on all three targets.
- **Pointer truncation on Windows x64 or 32-bit builds** → fix all six sites
  and add the `(int)&` static check; do not use `-fpermissive`.
- **Windows x86 regression from the ABI edit** → `long` and `int32_t` have the
  same width and alignment on Win32; run the full Windows x86 build and tests.
- **x64 link differs from the compile probe** → resolve the `x64-linux`
  packages with vcpkg and link `libpq_probe`, `bcrypt_probe`, both servers and
  `w2pp_tests` before declaring the target supported.
- **Legacy GCC warnings** → keep the existing warning policy and do not enable
  `-Werror`; fix only errors and the new pointer-width diagnostics.
- **CP949 comments** → GCC 13 accepts the existing `Code/ItemEffect.h`
  comments; verify the build and do not transcode runtime content files.
- **CI matrix cost and cache misses** → keep the jobs independent, key the
  vcpkg cache by triplet and keep the existing `fail-fast: false`.
- **Integration test flakiness** → reuse the existing temporary-tree, timeout
  and cleanup logic in `posix_smoke.sh`; add SIGTERM to the same structure.

## Migration Plan

Phases leave the tree buildable on Windows x86 and Linux i386 at every gate:

1. **Build scaffolding**: platform-aware CMake, `linux-x64-*` presets and
   `x64-linux` triplet; configure/build the current sources on x64 to confirm
   the remaining blockers.
2. **ABI and portability**: fixed-width `LearnedSkill` fields, `RecordCodec`
   casts, six pointer-to-int fixes, `sizeof(MSG_Action)`, the `sprintf` cleanup
   and the static-check extension.
3. **x64 runtime and tests**: link all x64 targets, run the unit tests, extend
   `posix_smoke.sh` with SIGTERM and run it under the x64 preset.
4. **CI and docs**: add the two x64 jobs, update the matrix and the Linux
   run/build documentation.
5. **Verification**: Windows x86 and Linux i386 Debug/Release regression;
   Linux x86_64 Debug/Release build, link and CTest; ABI/codec round-trip.

**Rollback:** revert the branch. Existing Windows x86 and Linux i386 presets and
runtime behavior are unchanged, no data or wire format changes are involved,
and the previous targets remain available throughout.

## Open Questions

- Whether Windows x64 should eventually become a supported target is deferred to
  a separate change; this design only makes the pointer-width fixes that would
  also benefit it.
- Whether the existing Linux i386 job should later be retired is out of scope;
  this change keeps it alongside x86_64.
