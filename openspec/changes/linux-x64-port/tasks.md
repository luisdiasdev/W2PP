# Tasks

## 1. Build target scaffolding

- [ ] 1.1 Make `CMakeLists.txt` target-aware: accept Windows x86 (Win32), Linux i386 and Linux x86_64, reject Windows x64, non-x86 Linux and other platforms with clear messages, scope MSVC flags/defines/runtime settings to Windows, and apply the Linux i386 `-malign-double`/`_TIME_BITS=64`/`_FILE_OFFSET_BITS=64` block plus the Catch2 `-mno-align-double` workaround only when `CMAKE_SIZEOF_VOID_P EQUAL 4`; verify the existing `x86-debug` and `linux-x86-debug` configure/build still succeed and an x64 Windows or ARM64 request fails clearly.
- [ ] 1.2 Add `linux-x64-debug`/`linux-x64-release` configure, build and test presets using Ninja and `VCPKG_TARGET_TRIPLET=x64-linux`; verify a clean Linux x86_64 configure resolves asio, Catch2 and libpq from the pinned manifest and generates the expected targets.

## 2. ABI and pointer-width portability

- [ ] 2.1 Replace the two bare `long LearnedSkill` fields in `STRUCT_MOB` and `STRUCT_MOBEXTRA::SaveCelestial` with `std::int32_t`, update the matching `static_cast<long>` casts in `Code/storage/RecordCodec.cpp`, and verify `AbiGuards.h` compiles on Windows x86, Linux i386 and Linux x86_64 with the 12-byte header and 7808/816/536/1352/840-byte records and the existing field offsets.
- [ ] 2.2 Remove the six pointer-to-int casts in `Code/Basedef.cpp` (lines 1384, 1430, 4545), `Code/DBSrv/CReadFiles.cpp` (line 292), `Code/TMSrv/SendFunc.cpp` (line 1399) and `Code/TMSrv/Server.cpp` (line 7796), using `STRUCT_ITEM` assignment for the item copies and direct byte-array indexing for the guild-sub reads; verify the Linux x86_64 build compiles without `-fpermissive` with no pointer-truncation errors, and the Windows x86 build reports no C4311/C4312/C4302 diagnostics for these sites.
- [ ] 2.3 Replace `sizeof(m)` with `sizeof(MSG_Action)` in `Code/TMSrv/_MSG_Action.cpp` (lines 272 and 278); verify an action reply is emitted with the 52-byte message size on both 32-bit and 64-bit targets.
- [ ] 2.4 Extend `tests/tools/check_platform_dependencies.cmake` and `.ps1` to reject pointer-to-int casts such as `(int)&value` while still masking comments and literals; inject such a cast in a scratch source and verify both checks fail with the file and line, then verify the clean tree passes.
- [ ] 2.5 Fix the `sprintf` argument mismatch in `Code/TMSrv/ProcessSecMinTimer.cpp:165`; verify the warning/error is gone and the log line still contains the connection index, open state and queued-byte count.
- [ ] 2.6 Verify the already-satisfied portable baseline on x86_64: `platform::ExecutablePath()` uses `/proc/self/exe`, `localtime_r` is selected on Linux, directory matching is case-sensitive on Linux, log paths use forward slashes, and no `<mbstring.h>` or `fopen_s` is used; verify the platform tests pass and `Code/ItemEffect.h` still compiles under GCC without transcoding runtime data.

## 3. Linux x86_64 runtime and tests

- [ ] 3.1 Start DBSrv and TMSrv from a temporary x64 runtime tree and verify dated files are created under `Log`/`DayLog` (not as literal backslash names) and that the runtime tree uses the existing relative layout.
- [ ] 3.2 Add SIGTERM coverage to `tests/integration/posix_smoke.sh` alongside the existing `quit` and SIGINT cases; run it through `tests/db/run_db_tests.sh` (or with `W2PP_PG_*` exported) so it does not skip, and verify each shutdown path exits with success, produces the expected logs, and uses the same graceful handler.
- [ ] 3.3 Verify the POSIX console on x86_64: a TTY starts the command reader, a pipe with `W2PP_FORCE_CONSOLE=1` executes commands in order, and a non-TTY without the flag does not start the reader.

## 4. Documentation and CI

- [ ] 4.1 Update `README.md` with the Linux x86_64 prerequisites, `linux-x64-debug`/`linux-x64-release` presets, build/test/run commands, the six-job matrix and the explicit note that Windows x64 is not supported; verify the documented x64 commands run as written and the existing Windows x86/Linux i386 commands still work.
- [ ] 4.2 Update `docs/operations.md` with the x64 runtime tree, console commands, `W2PP_FORCE_CONSOLE`, signal shutdown and exit codes, and `docs/platform-abstractions.md` with the fixed-width ABI rule, pointer-width rule, Linux executable path, path-case rules and source-encoding policy; verify the documented behavior against the x64 smoke-test tree.
- [ ] 4.3 Add `linux-x64-debug` and `linux-x64-release` entries with the `x64-linux` triplet to `.github/workflows/ci.yml`, keep the four Windows x86/Linux i386 jobs and `fail-fast: false`, make the multilib install step i386-only, and key the vcpkg archive cache by triplet; verify the workflow expands to six uniquely named jobs and the documented local commands reproduce each x64 job.

## 5. Cross-platform verification

- [ ] 5.1 On Windows x86, run the full Debug and Release configure/build and the complete CTest suite; verify the PowerShell server harnesses and the x86 behavior are unchanged.
- [ ] 5.2 On Linux i386, run the full Debug and Release configure/build and the complete CTest suite; verify the existing `linux-x86-*` presets still pass with the i386 ABI flags.
- [ ] 5.3 On Linux x86_64, run the full Debug and Release configure/build and link, then the complete CTest suite; run `posix-smoke` through `tests/db/run_db_tests.sh` (or with `W2PP_PG_*` exported) so it exercises the servers instead of reporting skipped, and verify every target links against the `x64-linux` packages.
- [ ] 5.4 On all supported targets, run the codec fixture replay and a record round-trip and confirm the 12-byte header and the 7808/816/536/1352/840-byte records match the pre-change bytes and sizes.
- [ ] 5.5 On Linux x86_64, confirm the servers start without a desktop, accept a loopback connection, reject an oversized/invalid frame with a logged close, and shut down cleanly through `quit`, SIGINT and SIGTERM.

## Workflow follow-up

- The `migrate-win32-to-asio` change is already archived; no prerequisite archive step remains.
- Archive this change after review and after the Windows x86, Linux i386 and Linux x86_64 verification tasks pass.
- Verify the archived capability specs reflect the final three-target matrix, the fixed-width ABI rule and the x64 CI jobs.
