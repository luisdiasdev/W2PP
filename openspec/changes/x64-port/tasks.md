# Tasks

## 1. Target matrix and build scaffolding

- [x] 1.1 Make `CMakeLists.txt` target-aware: accept Windows x86/x64 and Linux i386/x86_64, reject ARM/ARM64 and other platforms with clear messages, detect the compiler target with `_M_IX86`/`_M_X64` or `__i386__`/`__x86_64__`, and keep the pointer width consistent with the detected architecture; verify the existing `x86-debug` and `linux-x86-debug` configure/build still succeed and a Windows ARM64 or Linux AArch64 request fails clearly.
- [x] 1.2 Scope the MSVC flags/defines/runtime settings to Windows and the Linux i386 `-malign-double`/`_TIME_BITS=64`/`_FILE_OFFSET_BITS=64` block plus the Catch2 `-mno-align-double` workaround to `CMAKE_SIZEOF_VOID_P EQUAL 4`; on x86_64 keep only the `sizeof(time_t) == 8` check and the ABI guards.
- [x] 1.3 Add `x64-debug`/`x64-release` configure, build and test presets using Visual Studio 2022 x64 and `VCPKG_TARGET_TRIPLET=x64-windows`; verify a clean Windows x64 configure resolves asio, Catch2, libpq and tomlplusplus and generates the expected targets.
- [x] 1.4 Add `linux-x64-debug`/`linux-x64-release` configure, build and test presets using Ninja and `VCPKG_TARGET_TRIPLET=x64-linux`; verify a clean Linux x86_64 configure resolves the pinned manifest and generates the expected targets.
- [x] 1.5 Keep the Windows x86 release-tree default (`../release`) and make the Windows x64 copy opt-in by defaulting `W2PP_RELEASE_ROOT` to empty for x64; verify an x64 build does not overwrite the x86 `tmsrv.exe`/`dbsrv.exe`/PDBs and that an explicit root still copies them.

## 2. ABI and pointer-width portability

- [x] 2.1 Replace the two bare `long LearnedSkill` fields in `STRUCT_MOB` and `STRUCT_MOBEXTRA::SaveCelestial` with `std::int32_t`, update the matching `static_cast<long>` casts in `Code/storage/RecordCodec.cpp`, and verify `AbiGuards.h` compiles on Windows x86/x64 and Linux i386/x86_64 with the 12-byte header and 7808/816/536/1352/840-byte records and the existing field offsets.
- [x] 2.2 Remove the five pointer-to-int casts in `Code/Basedef.cpp` (lines 1387, 1433, 4327), `Code/TMSrv/SendFunc.cpp` (line 1399) and `Code/TMSrv/Server.cpp` (line 7552), using `STRUCT_ITEM` assignment for the item copies and `&g_pGuildSub[2 * Sub - 2]` for the guild-sub reads; verify the Linux x86_64 build compiles without `-fpermissive` and the Windows x64 build reports no C4311/C4312/C4302 diagnostics for these sites.
- [x] 2.3 Replace `sizeof(m)` with `sizeof(MSG_Action)` in `Code/TMSrv/_MSG_Action.cpp` (lines 272 and 278); verify an action reply is emitted with the 52-byte message size on both 32-bit and 64-bit targets, including the previously 4-byte blocked-grid branch.
- [x] 2.4 Extend `tests/tools/check_platform_dependencies.cmake` and `.ps1` to reject pointer-to-int casts such as `(int)&value` while still masking comments, string literals and ordinary integer conversions; inject such a cast in a scratch source and verify both checks fail with the file and line, then verify the clean tree passes.
- [x] 2.5 Fix the `sprintf` argument mismatch in `Code/TMSrv/ProcessSecMinTimer.cpp:165-166`; verify the warning is gone and the log line still contains the connection index, open state and queued-byte count.
- [x] 2.6 Verify the already-satisfied portable baseline on both x64 targets: `platform::ExecutablePath()` uses `_pgmptr`/`/proc/self/exe`, `localtime_r` is selected on Linux, directory matching is case-sensitive on Linux, log paths use forward slashes, and no `<mbstring.h>` or `fopen_s` is used; verify the platform tests pass and `Code/ItemEffect.h` still compiles under GCC without transcoding runtime data.

## 3. x64 runtime and tests

- [x] 3.1 On Windows x64, build and link both servers and run the existing PowerShell harnesses (`dbsrv_loopback.ps1`, `tmsrv_smoke.ps1`, the DB smoke/paths scripts and the guild restart script) against the x64 binaries; verify ports, loopback accept, console `quit` and shutdown exit codes match the x86 behavior.
- [x] 3.2 On Linux x86_64, start DBSrv and TMSrv from a temporary runtime tree and verify dated files are created under `Log`/`DayLog` (not as literal backslash names) and that the runtime tree uses the existing relative layout.
- [x] 3.3 Add SIGTERM coverage to `tests/integration/posix_smoke.sh` alongside the existing `quit` and SIGINT cases; run it through `tests/db/run_db_tests.sh` (or with `W2PP_PG_*` exported) so it does not skip, and verify each shutdown path exits with success, produces the expected logs and uses the same graceful handler.
- [x] 3.4 Verify the POSIX console on Linux x86_64: a TTY starts the command reader, a pipe with `W2PP_FORCE_CONSOLE=1` executes commands in order, and a non-TTY without the flag does not start the reader.

## 4. Documentation, CI and repository guide

- [x] 4.1 Update `README.md` with the four-target matrix, Windows x64 and Linux x86_64 prerequisites, `x64-debug`/`x64-release` and `linux-x64-debug`/`linux-x64-release` presets, build/test/run commands, the eight-job matrix and the x64 release-tree copy policy; verify the documented x64 commands run as written and the existing Windows x86/Linux i386 commands still work.
- [x] 4.2 Update `docs/operations.md` with the x64 runtime trees, console commands, `W2PP_FORCE_CONSOLE`, signal shutdown and exit codes, and `docs/platform-abstractions.md` with the fixed-width ABI rule, pointer-width rule, Linux executable path, path-case rules and source-encoding policy; verify the documented behavior against the x64 smoke-test tree.
- [x] 4.3 Add `x64-debug`/`x64-release` (`x64-windows`) and `linux-x64-debug`/`linux-x64-release` (`x64-linux`) entries to `.github/workflows/ci.yml`, keep the four Windows x86/Linux i386 jobs and `fail-fast: false`, make the multilib install step i386-only, keep Ninja available for every Linux job, and key the vcpkg archive cache by triplet; verify the workflow expands to eight uniquely named jobs and the documented local commands reproduce each x64 job.
- [x] 4.4 Update `AGENTS.md`: supported targets, the replaced “32-bit x86 only” invariant, x64 build/test commands, binary paths, the eight-job CI matrix, the known repo state (`x64-port`) and the definition of done; verify no statement still says only 32-bit x86 is supported.
- [x] 4.5 Optionally add `x64-debug`/`x64-release` configure/build/test tasks to `.vscode/tasks.json`; leave the launch configurations on the x86 release tree and document that x64 runs from the build tree unless `W2PP_RELEASE_ROOT` is set.

## 5. Cross-platform verification

- [x] 5.1 On Windows x86, run the full Debug and Release configure/build and the complete CTest suite; verify the PowerShell server harnesses and the x86 behavior are unchanged.
- [x] 5.2 On Windows x64, run the full Debug and Release configure/build and link, then the complete CTest suite; verify every target links against the `x64-windows` packages and the PowerShell harnesses pass.
- [x] 5.3 On Linux i386, run the full Debug and Release configure/build and the complete CTest suite; verify the existing `linux-x86-*` presets still pass with the i386 ABI flags.
- [x] 5.4 On Linux x86_64, run the full Debug and Release configure/build and link, then the complete CTest suite; run `posix-smoke` through `tests/db/run_db_tests.sh` (or with `W2PP_PG_*` exported) so it exercises the servers instead of reporting skipped, and verify every target links against the `x64-linux` packages.
- [x] 5.5 On all four targets, run the codec fixture replay and a record round-trip and confirm the 12-byte header and the 7808/816/536/1352/840-byte records match the pre-change bytes and sizes.
- [x] 5.6 On Windows x64 and Linux x86_64, confirm the servers start without a desktop, accept a loopback connection, reject an oversized/invalid frame with a logged close, and shut down cleanly through `quit` and SIGINT (and SIGTERM on Linux); confirm the other two targets are unchanged.

## Workflow follow-up

- The `migrate-win32-to-asio` change is already archived; no prerequisite archive step remains.
- Archive this change after review and after the Windows x86/x64 and Linux i386/x64 verification tasks pass.
- Verify the archived capability specs reflect the final four-target matrix, the fixed-width ABI rule, the pointer-width rule and the eight-job CI matrix.
