# x64 build readiness — investigation findings

**Date:** 2026-11-28  
**Update (2026-12-05):** the change was renamed to `x64-port` and now covers
Windows x64 as well as Linux x86_64; this report keeps the 2026-11-28 findings
as evidence and is not the current plan.  
**Status:** findings only; no source or build changes were made.  
**Scope:** what it would take to produce a 64-bit build of the W2PP servers, and
which issues block it today.

## 1. What "x64" means for this project

Two different targets share the name "x64", and they behave differently with
this codebase:

| Target | Data model | `sizeof(long)` | Record ABI |
|---|---|---|---|
| Windows x64 | LLP64 | 4 | **Matches the current Win32 x86 records** |
| Linux x86_64 | LP64 | 8 | **Breaks the current records without a source fix** |

The repository currently supports Windows x86 (`Win32`) and Linux i386 only.
The pending OpenSpec change `openspec/changes/linux-x64-port` covers Linux
x86_64 only and explicitly defers Windows x64. The two targets should be
decided separately before implementation.

## 2. Executive summary

**Windows x64 is close.** All 104 project `.cpp` files compile with the MSVC
x64 compiler today, and every guarded record still has the expected size and
field offsets. The blockers are the 32-bit-only CMake gate, the missing x64
presets/triplets, six pointer-to-int truncations that are only warnings on
MSVC (silent memory corruption at runtime), one `sizeof(pointer)` send-size
bug, and the shared release-tree copy that an x64 build would overwrite.

**Linux x86_64 is harder.** The CMake gate blocks configure, the two bare
`long` fields change the sizes of the guarded records and every message that
embeds them, and GCC rejects the six pointer-to-int casts as hard errors rather
than warnings. The planned `long` → fixed-width fix is sufficient for the ABI:
with that two-line change applied in a scratch copy, all guarded sizes and
offsets match Windows exactly.

**The existing `linux-x64-port` change is stale and incomplete.** Several of its
tasks were already implemented by the later Linux i386 port, it omits the
pointer-truncation sites entirely, and its preset names and dependency list no
longer match the current tree. It should be refreshed before implementation.

## 3. Evidence and probes

No repository files were modified for these probes.

### 3.1 Windows x64

- Compiled all 104 `Code/**/*.cpp` files with MSVC 14.44 (`vcvars64`, C++20,
  `/permissive`, the project's defines) against the existing vcpkg headers.
  **104/104 compiled, 0 errors.**
- The ABI probe (`Basedef.h` + `AbiGuards.h`) passed every `static_assert`:

| Symbol | Windows x64 |
|---|---:|
| `sizeof(void*)` | 8 |
| `sizeof(long)` | 4 |
| `sizeof(time_t)` | 8 |
| `HEADER` | 12 |
| `STRUCT_ACCOUNTFILE` | 7808 |
| `STRUCT_MOB` | 816 |
| `STRUCT_MOBEXTRA` | 536 |
| `STRUCT_CAPSULE` | 1352 |
| `STRUCT_SELCHAR` | 840 |
| `MSG_DBSaveMob` | 2696 |
| `MSG_CNFCharacterLogin` | 2632 |
| `MSG_Action` | 52 |

- MSVC reported the following x64-only warnings (these are the dangerous ones):

```
C4302/C4311/C4312  pointer truncation to int, 6 source locations
C4267              size_t to int, 25 locations (hygiene, not blocking)
C4473              sprintf argument count mismatch, 1 location
```

### 3.2 Linux x86_64

- ABI probe without changes:

| Symbol | Linux x64 | Expected | Delta |
|---|---:|---:|---:|
| `STRUCT_MOB` | 824 | 816 | +8 |
| `STRUCT_MOBEXTRA` | 552 | 536 | +16 |
| `STRUCT_CAPSULE` | 1376 | 1352 | +24 |
| `STRUCT_ACCOUNTFILE` | 7904 | 7808 | +96 |
| `offsetof(ACCOUNTFILE, Cargo)` | 3520 | 3488 | +32 |
| `offsetof(ACCOUNTFILE, mobExtra)` | 5640 | 5608 | +32 |
| `offsetof(CAPSULE, extra)` | 824 | 816 | +8 |

  `AbiGuards.h` fails as designed, so `Basedef.cpp` and
  `tests/storage/RecordCodecTests.cpp` cannot build.
- The full GCC x64 compile processed all 104 project sources: 100 compiled and
  the same four files failed (`Basedef.cpp`, `DBSrv/CReadFiles.cpp`,
  `TMSrv/SendFunc.cpp`, `TMSrv/Server.cpp`). `Basedef.cpp` fails on the ABI
  asserts; all four fail on the pointer-to-int casts, which GCC treats as
  hard errors (not warnings).
- Re-running the probe against the scratch copy with the two `long` fields
  fixed (and therefore a correct ABI) leaves exactly the same four files and
  only the pointer-cast errors. No other Linux-specific source error was found.

### 3.3 Validating the planned ABI fix

In a scratch copy of `Code/`, replacing only the two `long LearnedSkill`
declarations with `int LearnedSkill` and re-running the Linux x64 probe gives:

```
ACCOUNTFILE=7808  MOB=816  MOBEXTRA=536  CAPSULE=1352  SELCHAR=840
Char=224  Cargo=3488  mobExtra=5608  capsule.extra=816
MSG_DBSaveMob=2696  MSG_CNFCharacterLogin=2632  MSG_Action=52
```

Every value matches the Windows x86/x64 values, and `AbiGuards.h` compiles
cleanly on Linux x64 with that change. This confirms the LP64 problem is
limited to the two `long` fields.

## 4. Main blockers

### B1 — The build gate rejects x64 (both targets) — **P0**

`CMakeLists.txt:8-24` aborts configure whenever `CMAKE_SIZEOF_VOID_P` is not 4.
`CMakePresets.json` only defines `x86-debug`, `x86-release`,
`linux-x86-debug` and `linux-x86-release`; every preset selects an x86 vcpkg
triplet. No x64 configuration can be generated today.

**Change:** replace the pointer-size gate with an explicit supported-target
matrix, then add x64 configure/build/test presets and the matching
`x64-windows` / `x64-linux` vcpkg triplets.

### B2 — LP64 changes the persisted records (Linux x64 only) — **P0**

`Code/Basedef.h:484` and `:578` declare `long LearnedSkill`. On Windows x64
`long` stays 4 bytes, so Windows x64 is safe. On Linux x64 it becomes 8 bytes,
growing `STRUCT_MOB`, `STRUCT_MOBEXTRA`, `STRUCT_CAPSULE`,
`STRUCT_ACCOUNTFILE`, and every message that embeds them.

This is not just a compile failure: `Code/storage/LegacyImporter.cpp:179`,
`:438` compare file sizes against `sizeof(...)`, so an unfixed Linux x64 build
would reject real 7808/1352-byte files and write incompatible records.

**Change:** use a fixed-width 32-bit type (`std::int32_t`) for both fields;
update the two `static_cast<long>` casts in
`Code/storage/RecordCodec.cpp:135` and `:393` to the same type. The scratch
probe in §3.3 confirms this restores every guarded size and offset.

### B3 — Pointer-to-int truncation (both targets) — **P0**

These sites cast a 64-bit address to `int` and then dereference it:

| File | Line | Expression |
|---|---:|---|
| `Code/Basedef.cpp` | 1384 | `(void*)(((int)&g_pGuildSub - 2) + 2 * Sub)` |
| `Code/Basedef.cpp` | 1430 | same guild-sub expression |
| `Code/Basedef.cpp` | 4545 | `*(int*)((int)&ItemTemp[i] + 4)` |
| `Code/DBSrv/CReadFiles.cpp` | 292 | `*(int*)((int)&file.Cargo[Pos] + 4)` |
| `Code/TMSrv/SendFunc.cpp` | 1399 | `*(int*)((int)&sm_sl.List[i] + 4)` |
| `Code/TMSrv/Server.cpp` | 7796 | `*(int*)((int)&pMob[conn].MOB.Carry[i] + 4)` |

On MSVC x64 these compile with C4311/C4302/C4312 warnings and truncate the
address at runtime (undefined behavior / corruption). On GCC x64 they are
hard compile errors, so Linux x64 cannot build at all.

**Change:** remove the integer round-trip. The four item-copy pairs are
equivalent to a plain `STRUCT_ITEM` assignment
(`ItemTemp[i] = Item[MaxBufferIndex];`, `file.Cargo[Pos] = tempsour;`,
`sm_sl.List[i] = pMob[...].Carry[invpos];`, `pMob[...].Carry[i] = Prize;`).
The two guild-sub reads should index the byte array directly, for example
`&g_pGuildSub[2 * Sub - 2]`.

### B4 — `sizeof(pointer)` used as a packet length — **P0/P1**

`Code/TMSrv/_MSG_Action.cpp:272` and `:278` call
`SendOneMessage((char*)m, sizeof(m))` / `AddMessage(..., sizeof(m))`, where
`m` is a pointer. On x86 this sends 4 bytes; on x64 it sends 8. Both are
wrong, and x64 changes the malformed frame size. Line 287 in the same
function already uses the correct form.

**Change:** `sizeof(MSG_Action)` (52 bytes on both x64 targets).

### B5 — Linux x64 ABI flags are still i386-specific — **P1**

`CMakeLists.txt:35-56` applies `-malign-double`, `_TIME_BITS=64` and
`_FILE_OFFSET_BITS=64` to every Linux build and then requires
`sizeof(void*) == 4`. These exist to emulate the Win32 x86 ABI on i386.
On x86_64 the default alignment and 64-bit `time_t` already match; the flags
are unnecessary and the pointer check is wrong. The Catch2
`-mno-align-double` workaround at `CMakeLists.txt:440-448` is likewise only
needed for i386.

**Change:** scope the i386 block and the Catch2 workaround to
`CMAKE_SIZEOF_VOID_P EQUAL 4`; for x64 keep only the `sizeof(time_t) == 8`
check (and the existing `AbiGuards.h` assertions).

### B6 — x64 dependencies and link are not installed/verified — **P1**

The CMake build requires `asio`, `Catch2` and `PostgreSQL::PostgreSQL`
(`libpq`) for every triplet. `x64-windows` and `x64-linux` triplets exist in
the pinned vcpkg checkout, and the manifest baseline should resolve them, but
this environment only has x86 packages installed. The x64 compile probes used
the existing x86 headers and therefore do **not** prove x64 linking.

**Change:** add the x64 presets and let vcpkg install the x64 packages; verify
`libpq_probe`, `bcrypt_probe`, both servers and `w2pp_tests` link before
declaring the target supported.

### B7 — The release-tree copy is shared by both architectures — **P1**

`CMakeLists.txt:357-389` defaults `W2PP_RELEASE_ROOT` to `../release` and
`cmake/copy_to_release.cmake` copies `tmsrv.exe`/`dbsrv.exe` and their PDBs
into `../release/TMSRV/run` and `../release/DBSRV/run`. Building x64 Debug or
Release would overwrite the x86 executables and symbols in that tree.

**Change:** make the release root architecture-specific (for example
`../release/x64/...`) or make the copy opt-in for x64, and update the VS Code
launch/task paths accordingly.

### B8 — CI, tests and documentation still describe x86 only — **P1**

- `.github/workflows/ci.yml:24-40` has exactly four x86 jobs; the Linux
  prerequisite step installs multilib unconditionally.
- `README.md:17-42, 94-131` states both targets are 32-bit and documents only
  x86 presets.
- `docs/operations.md` and `.vscode/{tasks,launch}.json` use
  `build/x86-debug` and the x86 release tree.
- `tests/integration/*.ps1` fall back to `build\x86-debug\Debug` when no
  `-ExeDir` is supplied.
- `tests/storage/RecordCodecTests.cpp` includes `AbiGuards.h`, so it is the
  test-side gate for B2.

**Change:** add the chosen x64 jobs to CI (one per host/configuration),
make the Linux prerequisite step conditional on an i386 job, update the
documented matrix and run commands, and update the development launch paths.

### B9 — Incidental defects surfaced by the x64 build — **P2**

- `Code/TMSrv/ProcessSecMinTimer.cpp:165` has a `sprintf` format with four
  `%d` specifiers and only three arguments (MSVC C4473). This is a latent bug
  that x64 varargs makes more unpredictable.
- The 25 C4267 (`size_t` → `int`) warnings are mostly `strlen` results and
  fixed-size buffers. They are not x64 blockers, but a clean x64 build should
  either cast explicitly or widen the locals.

## 5. Next changes, in order

### Phase 0 — Decide the target matrix

Choose one of:

1. **Windows x64 only** (smallest scope; no ABI change required).
2. **Windows x64 + Linux x86_64** (matches the pending OpenSpec change's
   intent; requires B2 and B3).
3. **Add x64 alongside the existing x86 targets** (largest scope; keeps both
   data models and both release trees).

Recommendation: if the goal is "a x64 build" generally, do (2) and keep x86
as a supported target during the transition. If the goal is specifically to
run on Windows, (1) is viable and avoids the LP64 work.

### Phase 1 — Build scaffolding

1. Replace the `CMAKE_SIZEOF_VOID_P == 4` gate in `CMakeLists.txt` with an
   explicit target check for the chosen matrix.
2. Add `x64-debug`/`x64-release` (Visual Studio, `x64`, `x64-windows`) and/or
   `linux-x64-debug`/`linux-x64-release` (Ninja, `x64-linux`) presets, including
   build and test presets.
3. Scope the Linux i386 alignment/time flags and the Catch2 workaround to
   `CMAKE_SIZEOF_VOID_P EQUAL 4`.
4. Make the post-build release copy architecture-specific or opt-in.

### Phase 2 — Source portability

5. Fix the six pointer-to-int sites (B3), preferably by removing the manual
   byte copies in favor of `STRUCT_ITEM` assignment.
6. Fix `sizeof(m)` in `_MSG_Action.cpp` (B4).
7. For Linux x64, change the two `LearnedSkill` fields and the two
   `RecordCodec` casts to a fixed-width 32-bit type (B2).
8. Fix the `sprintf` argument mismatch (B9).

### Phase 3 — Verify

9. Windows x64: configure, build and link Debug and Release; run the complete
   CTest suite and the existing PowerShell integration harnesses.
10. Linux x64: configure, build and link both configurations; run the unit
    tests and `posix_smoke.sh` (or its successor).
11. Confirm the ABI guards and a record round-trip produce the same
    12-byte header and 7808/816/536/1352/840-byte records as x86.
12. Rebuild and test x86 after the source changes; the `long` → `int32_t`
    change must be byte-identical on Windows x86/x64.

### Phase 4 — CI and documentation

13. Add the chosen x64 jobs to `.github/workflows/ci.yml`; keep the existing
    x86 jobs until the transition is complete.
14. Update `README.md`, `docs/operations.md`,
    `docs/platform-abstractions.md` and `.vscode/*` for the new presets,
    binaries, release tree and matrix.
15. Refresh `openspec/changes/linux-x64-port` (see §6) or replace it with a
    change that covers the selected matrix.

## 6. The existing `linux-x64-port` OpenSpec change

The change in `openspec/changes/linux-x64-port/` was created on 2026-11-17,
before the Linux i386 port landed in `f9a49a3` (2026-11-19). It should be
refreshed rather than applied as-is:

**Already done in the current tree:**

- Linux executable path via `/proc/self/exe`
  (`Code/platform/Path.cpp:31-46`).
- `localtime_s`/`localtime_r` split (`Code/platform/Clock.cpp:18-25`,
  `Code/storage/AccountRepository.cpp`).
- Windows-only case folding in `DirectoryIterator`
  (`Code/platform/FileSystem.cpp:15-22`).
- Forward-slash log/dump paths (no backslash literals remain in `Code/`).
- Removal of the dead `<mbstring.h>`/`_mbschr` code (it survives only in a
  comment).
- A POSIX smoke test (`tests/integration/posix_smoke.sh`) and the POSIX
  platform-dependency check.

**Missing or stale:**

- The pointer-to-int sites (B3) are not mentioned at all; on GCC x64 they are
  build errors, not warnings.
- The `sizeof(m)` send bug (B4) is not mentioned.
- The preset names are `linux-debug`/`linux-release` instead of the current
  `linux-x86-*` convention; x64 should be `linux-x64-*`.
- The design document still describes the manifest as `asio` + `catch2`;
  `libpq` was added by the PostgreSQL migration.
- The change says `migrate-win32-to-asio` must be archived first; that is
  already true.
- It defers Windows x64, so it does not answer the Windows-x64 question.
- It assumes the base capability specs still describe an x86-only matrix;
  they now describe Windows x86 + Linux i386.

## 7. Acceptance criteria for "x64 build done"

- Configure, build and link Debug and Release on every selected x64 host.
- `AbiGuards.h` passes; the 12-byte header and 7808/816/536/1352/840-byte
  records are byte-identical to the x86 build.
- Zero pointer-truncation diagnostics (C4311/C4312/C4302 on MSVC; no
  `-fpermissive` workaround on GCC).
- `w2pp_tests` and the platform/transport codec tests pass.
- The server smoke tests start, accept a loopback connection and shut down
  through `quit` and SIGINT on Linux; the Windows harnesses pass on Windows.
- The existing x86 builds and tests remain green.
- CI runs the chosen x64 matrix, and the documentation/launch paths match.

## 8. Open decisions

1. **Windows x64 vs Linux x64 vs both.** This determines whether B2 is
   required (Linux) or optional cleanup (Windows only).
2. **Keep x86?** Keeping both architectures requires separate release roots
   and a larger CI matrix.
3. **Release tree layout.** A per-architecture subtree is the least
   destructive; disabling the copy for x64 is the smallest change.
4. **When to convert `long` to fixed-width.** Doing it for Windows x64 too
   gives one source layout on all targets, at the cost of touching the
   persisted-record headers during the Windows change.

## 9. Limits of this investigation

- No x64 binary was linked or executed. The x64 vcpkg packages are not
  installed in this environment; the compile probes used the existing x86
  headers (architecture-neutral for asio/Catch2, and sufficient to parse the
  project sources).
- The Windows x64 compile probe covered all 104 project sources but did not
  link `libpq`, `Ws2_32` or the Catch2 runtime.
- The Linux x64 probe ran under WSL/Ubuntu 24.04 with GCC 13.3. All 104 project
  sources were processed: 100 compiled, and the four files listed in §3.2
  failed on the ABI asserts and the pointer casts only.
- No runtime, database, loopback or smoke-test verification was performed.
