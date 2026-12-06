# Tasks

## 1. Build system

- [ ] 1.1 Restrict the configure gate in `CMakeLists.txt` to a Windows `_M_X64` target and a Linux `__x86_64__` target, and rewrite the platform/ARM/architecture diagnostics so they name only `windows-x64-*` and `linux-x64-*`; verify `cmake --preset windows-x64-debug` and `cmake --preset linux-x64-debug` configure, and verify a `-m32` toolchain and an ARM toolchain each fail with the new message.
- [ ] 1.2 Delete the i386 ABI block in `CMakeLists.txt` (`-malign-double`, `_TIME_BITS=64`, `_FILE_OFFSET_BITS=64`, the `W2PP_LINUX_I386_ABI` probe and its diagnostic) and keep only the Linux `sizeof(time_t) == 8` check; verify `linux-x64-debug` configures and `rg -n 'malign-double|W2PP_LINUX_I386' CMakeLists.txt` returns nothing.
- [ ] 1.3 Delete the `-mno-align-double` source property for `tests/db/DbMain.cpp` and update the alignment comment at the top of that file; verify `w2pp_db_tests` builds on `linux-x64-debug` and the managed DB suite still runs.
- [ ] 1.4 Remove the `W2PP_TARGET_WIN32_X86` branch so `W2PP_RELEASE_ROOT` defaults to empty on every target, and update the cache-variable help text; verify a default build writes nothing into `../release` and `-DW2PP_RELEASE_ROOT=<tmp>` copies `tmsrv`/`dbsrv` plus the Debug PDBs into `<tmp>/TMSRV/run` and `<tmp>/DBSRV/run`.
- [ ] 1.5 Rewrite `CMakePresets.json` to exactly four configure/build/test presets: `windows-x64-debug`/`windows-x64-release` (VS 2022 x64, `x64-windows`, `build/windows-x64-<config>`) and `linux-x64-debug`/`linux-x64-release` (Ninja, `x64-linux`, no `-m32`, no triplet overlay, `build/linux-x64-<config>`); verify `cmake --list-presets` shows only those names and each of the four configures cleanly.

## 2. CI

- [ ] 2.1 Reduce the `validate` matrix in `.github/workflows/ci.yml` to four entries (Windows x64 Debug/Release, Linux x86_64 Debug/Release) using the new preset names and keeping `fail-fast: false`; verify the expanded matrix has four uniquely named jobs and no `x86`/`i386` entry.
- [ ] 2.2 Delete the multilib installation and `-m32` probe from the Linux prerequisite step and drop the `arch` matrix field and its conditionals; verify the step installs only `ninja-build` and `rg -n 'multilib|-m32|arch ==' .github/workflows/ci.yml` returns nothing.
- [ ] 2.3 Move the PostgreSQL flag to the `linux-x64-debug` entry and keep the archive cache keyed by preset/triplet and the DB log upload tied to that job; verify the workflow still runs `ctest -L db` on exactly one job and the cache key stays unique per job.
- [ ] 2.4 Exercise the workflow with a manual `workflow_dispatch` run on the branch; verify all four jobs configure, build and pass their non-integration gate and the PostgreSQL step runs on `linux-x64-debug`.

## 3. Developer tooling, docs and specs

- [ ] 3.1 Update `.vscode/tasks.json` and `.vscode/launch.json` to the `windows-x64-*` presets, `build/windows-x64-<config>` paths and the opt-in `W2PP_RELEASE_ROOT` policy; verify every task and launch configuration references a preset or directory that exists in the new layout.
- [ ] 3.2 Update the `-ExeDir` fallbacks in `tests/integration/*.ps1` to `build\windows-x64-debug\Debug` and fix the release-tree comments that assume an x86 build; verify each script resolves the binaries when run without `-ExeDir` from the repository root.
- [ ] 3.3 Rewrite the build sections of `README.md` for the two-target matrix: `windows-x64-*` and `linux-x64-*` commands, no multilib prerequisite, the new build directories and the opt-in release copy; verify the documented commands run as written and no removed preset or 32-bit requirement is still mentioned.
- [ ] 3.4 Update `docs/operations.md` (target/preset/executable table, example commands such as the loopback and smoke invocations, release-tree policy) and `docs/platform-abstractions.md` (supported targets, frozen Win32 x86 reference layout, removal of the i386 alignment/time flags); verify the documented paths and commands match the new presets.
- [ ] 3.5 Update `AGENTS.md`: supported targets, the ABI invariant, preset/build/test commands, binary paths, the four-job CI matrix, the WSL2 validation instructions and the definition of done; verify no statement still claims Windows x86 or Linux i386 support.
- [ ] 3.6 Sweep the repository for leftovers (`x86-debug`, `x86-release`, `x64-debug`, `linux-x86-`, `x86-windows`, `x86-linux`, `-m32`, `malign-double`, `Win32 x86` presets) outside `openspec/changes/archive/` and `docs/reports/`; verify zero matches and confirm the archived change history was left untouched.
- [ ] 3.7 Confirm the delta specs and the updated main-spec purposes are coherent; verify `openspec validate --specs` and `openspec validate drop-x86-build-targets` both pass.

## 4. Verification

- [ ] 4.1 On Windows, run `cmake --preset windows-x64-debug`/`-release`, build and run the full CTest suite, including the PowerShell harnesses; verify both configurations pass and that no 32-bit artifact or stale `build/x86-*` dependency is involved.
- [ ] 4.2 On Windows, configure once with `-DW2PP_RELEASE_ROOT=<tmp>` and build both servers; verify only `tmsrv.exe`/`dbsrv.exe` and the Debug PDBs appear under `<tmp>` and that a default build leaves the existing `../release` tree byte-identical.
- [ ] 4.3 Validate the Linux targets through the WSL2 clone: configure, build and run `ctest --preset linux-x64-debug -LE integration` and the same for `linux-x64-release`; verify both are green and that no multilib package is required.
- [ ] 4.4 On the WSL2 clone, run `ctest --preset linux-x64-debug -L db` with Docker Compose available; verify the PostgreSQL suite passes, or report it as explicitly skipped with the reason.
- [ ] 4.5 Replay the codec fixtures and a record round-trip on both targets and confirm `Code/AbiGuards.h` still compiles unchanged; verify the 12-byte header and the 7808/816/536/1352/840-byte records and their field offsets match the pre-change values.

## Workflow follow-up

- Archive the change after review and after the Windows x64 and Linux x86_64 verification tasks pass.
- Verify the archived capability specs describe only the two-target matrix, the four presets and the opt-in release-tree copy.
