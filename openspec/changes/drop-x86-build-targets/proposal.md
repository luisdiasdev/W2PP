# Proposal

## Why

The project still builds four targets: Windows x86 (Win32), Windows x64, Linux
i386 and Linux x86_64. The two 32-bit targets are now the only reason for the
32-bit multilib toolchain, the i386 `-malign-double`/`_TIME_BITS` ABI emulation,
the Catch2 alignment workaround, the community `x86-linux` vcpkg triplet
overlay, half of the CI matrix and a large part of the build documentation.
Since the `x64-port` change landed, both 64-bit targets are green in CI and in
the integration harnesses, so the 32-bit targets only double the build surface
and hide x64 regressions behind a second, emulated ABI.

This change makes the repository **x64-only**: Windows x64 and Linux x86_64
stay supported, Windows x86 and Linux i386 are removed everywhere. The frozen
Win32 x86 record and wire layout stays pinned in `Code/AbiGuards.h` and in the
specs as a defensive contract on both 64-bit targets, so the on-disk and
on-wire bytes the closed-source client needs cannot drift.

## What Changes

- **BREAKING — build targets**: remove Windows x86 (Win32) and Linux i386 as
  supported targets. Only Windows x64 and Linux x86_64 remain.
- **Presets become explicit**: the Windows presets are renamed
  `x64-debug`/`x64-release` → `windows-x64-debug`/`windows-x64-release`, with
  build directories `build/windows-x64-<config>`; the Linux presets stay
  `linux-x64-debug`/`linux-x64-release` with `build/linux-x64-<config>`. Four
  configure/build/test presets remain, each naming its platform and
  architecture.
- **Configure gate**: accept only an MSVC `_M_X64` target and a GCC/Clang
  `__x86_64__` target. A 32-bit toolchain, ARM/ARM64 and any other platform
  fails configure with a message that names the remaining presets.
- **ABI emulation removed**: delete the i386 block (`-malign-double`,
  `_TIME_BITS=64`/`_FILE_OFFSET_BITS=64`, the `W2PP_LINUX_I386_ABI` probe), the
  `-mno-align-double` source property for `tests/db/DbMain.cpp`, and the
  `x86-linux` triplets/overlay. Keep the 64-bit `time_t` assertion for Linux
  and keep `Code/AbiGuards.h` pinning the 12-byte header plus the
  7808/816/536/1352/840-byte records and their field offsets.
- **vcpkg manifest**: resolve only the `x64-windows` and `x64-linux` triplets;
  `tomlplusplus` stays header-only as a standing project invariant.
- **CI**: the matrix shrinks from eight jobs to four (Windows x64 Debug/Release,
  Linux x86_64 Debug/Release). The multilib install and `-m32` probe are
  deleted, the Linux prerequisite step no longer depends on the architecture,
  and the PostgreSQL integration suite moves to the `linux-x64-debug` job.
- **Release tree**: no preset copies into `../release` by default any more.
  `tmsrv`/`dbsrv` are copied (with the Debug PDB) only when the build is
  configured with an explicit `-DW2PP_RELEASE_ROOT=<path>`.
- **Developer tooling**: `.vscode` tasks and launch configurations, the
  PowerShell harness fallback paths and the documented example commands move
  from `build/x86-*` to `build/windows-x64-*`.
- **Documentation**: `README.md`, `docs/operations.md`,
  `docs/platform-abstractions.md` and `AGENTS.md` describe a two-target
  matrix, x64-only prerequisites and the opt-in release copy.
- **Unchanged**: frame/record bytes, ports, persistence schema, content packs,
  settings keys, runtime behavior and the server sources. No C++ behavior is
  intended to change.

## Capabilities

### New Capabilities

None — this change removes targets from existing capabilities.

### Modified Capabilities

- `build/cmake-vcpkg`: the supported target matrix shrinks to Windows x64 and
  Linux x86_64, the presets are renamed, the i386 ABI emulation is dropped and
  the release-tree copy becomes opt-in everywhere.
- `build/ci-validation`: the matrix becomes four x64 jobs, the Linux 32-bit
  prerequisite requirement is removed and the PostgreSQL gate moves to
  `linux-x64-debug`.
- `platform/win32-free-code`: the platform and portability requirements are
  restated for two 64-bit targets only, with the Win32 x86 layout kept as the
  frozen reference.
- `host/headless-runtime`: POSIX and Windows console requirements no longer
  enumerate i386/Windows x86 targets.

## Impact

- **Build files**: `CMakeLists.txt`, `CMakePresets.json`, plus the configure
  diagnostics and `W2PP_RELEASE_ROOT` default.
- **CI**: `.github/workflows/ci.yml` (four jobs, no multilib step, DB suite on
  `linux-x64-debug`).
- **Tooling/tests**: `.vscode/tasks.json`, `.vscode/launch.json`,
  `tests/integration/*.ps1` fallback `-ExeDir`, and the
  `tests/db/DbMain.cpp` alignment workaround plus its comment.
- **Docs**: `README.md`, `docs/operations.md`, `docs/platform-abstractions.md`,
  `AGENTS.md`, and the four delta specs above. Generated reports under
  `docs/reports/` are left untouched.
- **Compatibility**: runtime behavior, wire format, record bytes, ports and
  content formats are unchanged; only the set of buildable targets shrinks.
  Existing `build/x86-*` and `build/linux-x86-*` directories become stale and
  are not migrated.
- **Out of scope**: Windows-on-ARM, ARM64 Linux, macOS, BSD, non-x86 Linux,
  cross-compilation, packaging/service units, and any layout change to the
  frozen record ABI.
