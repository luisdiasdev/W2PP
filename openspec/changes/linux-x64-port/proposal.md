# Proposal

## Why

The repository now builds and runs both servers on Windows x86 and Linux i386,
but it cannot produce a native Linux x86_64 build: configure rejects any 64-bit
pointer width, the two bare `long` fields in the persisted records grow under
LP64, and six pointer-to-int casts become hard GCC errors. That gap blocks
native Linux x86_64 build, test and deployment even though the Win32/asio
migration and the Linux i386 port already removed nearly all platform coupling.

## What Changes

- **Build system**: add native Linux x86_64 configure/build/test presets
  (`linux-x64-debug`, `linux-x64-release`) using the vcpkg `x64-linux`
  triplet, and keep the existing Windows x86 and Linux i386 presets. Configure
  SHALL reject Windows x64, non-x86 Linux and other unsupported targets with a
  clear message.
- **ABI normalization**: replace the two bare `long LearnedSkill` fields in
  `STRUCT_MOB` and the nested `SaveCelestial` block of `STRUCT_MOBEXTRA` with a
  fixed-width 32-bit type, and update the matching `RecordCodec` casts, so the
  12-byte header and the 816/536/1352/7808/840-byte records stay byte-identical
  on Windows x86, Linux i386 and Linux x86_64. The on-disk and wire formats do
  not change.
- **Pointer-width portability**: remove the six pointer-to-int casts that GCC
  rejects on x86_64 (and MSVC only warns about), replace the item copies with
  `STRUCT_ITEM` assignments, and fix the `sizeof(pointer)` packet length in the
  action handler.
- **Build checks**: extend the existing platform-dependency checks to reject
  pointer-to-int casts, so the x64 portability fixes cannot regress silently.
- **Linux verification**: run the existing POSIX smoke test under the x64
  preset, add SIGTERM coverage alongside the existing quit and SIGINT cases,
  and verify that all targets link and the unit/codec tests pass on x86_64.
- **CI**: add `linux-x64-debug` and `linux-x64-release` jobs to the existing
  GitHub Actions matrix while keeping the four Windows x86 and Linux i386 jobs.
  The x64 jobs install Ninja and the native toolchain, not the i386 multilib
  packages, and run the same non-integration test gate.
- **Documentation**: document Linux x86_64 prerequisites, presets, build/test
  and run commands, the expanded platform matrix and the fact that Windows x64
  remains out of scope.
- **Compatibility**: ports, wire format, account/character/capsule record bytes
  and content-file formats remain unchanged.
- **BREAKING — supported platforms**: the build contract expands from
  "Windows x86 + Linux i386" to "Windows x86 + Linux i386 + Linux x86_64".
  Windows x64 is still unsupported.

## Capabilities

### New Capabilities

None — the change extends the existing build, CI, host and platform
capabilities to a second Linux target.

### Modified Capabilities

- `build/cmake-vcpkg`: adds the Linux x86_64 presets and triplet, expands the
  supported target matrix, and makes the ABI and pointer-width rules explicit
  for both 32-bit and 64-bit targets.
- `build/ci-validation`: adds Linux x86_64 jobs to the hosted matrix and makes
  the Linux prerequisite step depend on the target architecture.
- `platform/win32-free-code`: adds the pointer-width portability contract and
  records that the existing CP949 source comments are accepted by the Linux
  toolchain without transcoding runtime data.
- `host/headless-runtime`: pins the POSIX terminal and SIGINT/SIGTERM behavior
  that the x64 smoke test exercises; no new host subsystem is introduced.

## Impact

- **Code**: `CMakeLists.txt`, `CMakePresets.json`, `Code/Basedef.h`,
  `Code/storage/RecordCodec.cpp`, `Code/Basedef.cpp`,
  `Code/DBSrv/CReadFiles.cpp`, `Code/TMSrv/SendFunc.cpp`,
  `Code/TMSrv/Server.cpp`, `Code/TMSrv/_MSG_Action.cpp`,
  `Code/TMSrv/ProcessSecMinTimer.cpp`,
  `tests/tools/check_platform_dependencies.cmake`,
  `tests/tools/check_platform_dependencies.ps1`,
  `tests/integration/posix_smoke.sh`, and the build/test documentation.
- **Build**: new `linux-x64-debug`/`linux-x64-release` presets and the
  `x64-linux` vcpkg triplet; no new third-party dependency (`asio`, `catch2`
  and `libpq` are already in the manifest).
- **CI**: two new Linux x86_64 jobs in `.github/workflows/ci.yml`; the existing
  Windows x86 and Linux i386 jobs stay.
- **Runtime**: Linux x86_64 binaries gain no new server behavior; the existing
  executable-relative paths, console handling and signals are verified on the
  new target. Windows x86 and Linux i386 behavior is unchanged.
- **Compatibility**: wire format, ports, account/character/capsule record bytes
  and content-file formats remain unchanged.
- **Out of scope**: Windows x64, macOS, BSD, Windows-on-ARM, non-x86 Linux,
  cross-compilation, container packaging, service-manager units and changing or
  dropping the existing Windows x86 or Linux i386 targets.
