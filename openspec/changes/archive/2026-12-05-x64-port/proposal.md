# Proposal

## Why

The repository builds and runs both servers on Windows x86 and Linux i386, but
it cannot produce a 64-bit build on either supported host. Configure rejects any
64-bit pointer width, the two bare `long` fields in the persisted records grow
under LP64, and five pointer-to-int casts are hard errors on GCC x86_64 and
silent truncations on MSVC x64. The on-disk and on-wire layouts are already
independent of pointer width; the gap is the build gate, the record fields and
a small set of pointer-width assumptions.

## What Changes

- **Build matrix**: add Windows x64 and Linux x86_64 configure/build/test
  presets (`x64-debug`/`x64-release`, `linux-x64-debug`/`linux-x64-release`)
  alongside the existing Windows x86 and Linux i386 presets. Configure SHALL
  reject ARM/ARM64 and other unsupported targets with a clear message.
- **Architecture detection**: verify the compiler target, not just pointer
  width, so a 32-bit ARM or 64-bit ARM build cannot pass the configure gate.
- **ABI normalization**: replace the two bare `long LearnedSkill` fields in
  `STRUCT_MOB` and `STRUCT_MOBEXTRA::SaveCelestial` with a fixed-width 32-bit
  type, update the matching `RecordCodec` casts, and keep the 12-byte header
  and the 816/536/1352/7808/840-byte records byte-identical on Windows x86,
  Windows x64, Linux i386 and Linux x86_64.
- **Pointer-width portability**: remove the five pointer-to-int casts that GCC
  rejects on x86_64 and MSVC truncates on x64, replace the item copies with
  `STRUCT_ITEM` assignments, and fix the `sizeof(pointer)` packet length in the
  action handler.
- **Build checks**: extend the existing platform-dependency checks to reject
  pointer-to-int casts, so x64 portability cannot regress silently.
- **Runtime verification**: run the unit/codec tests and the existing Windows
  PowerShell harnesses on Windows x64, and the POSIX smoke test plus SIGTERM
  coverage on Linux x86_64.
- **CI**: add Windows x64 and Linux x86_64 Debug/Release jobs to the hosted
  matrix while keeping the four Windows x86 and Linux i386 jobs.
- **Documentation**: document the four-target matrix, the x64 prerequisites and
  presets, the release-tree copy policy, and amend `AGENTS.md`, which currently
  states that only 32-bit x86 is supported.
- **Compatibility**: ports, wire format, account/character/capsule record bytes
  and content-file formats remain unchanged.

## Capabilities

### New Capabilities

None — the change extends the existing build, CI, host and platform
capabilities to two additional targets.

### Modified Capabilities

- `build/cmake-vcpkg`: adds Windows x64 and Linux x86_64 presets and triplets,
  expands the supported target matrix, and makes the ABI and pointer-width
  rules explicit for both 32-bit and 64-bit targets.
- `build/ci-validation`: adds Windows x64 and Linux x86_64 jobs and makes the
  Linux prerequisite step depend on the target architecture.
- `platform/win32-free-code`: adds the pointer-width portability contract and
  records that the existing CP949 source comments are accepted by both
  toolchains without transcoding runtime data.
- `host/headless-runtime`: pins the POSIX terminal and SIGINT/SIGTERM behavior
  that the Linux x64 smoke test exercises; Windows console behavior is
  unchanged.

## Impact

- **Code**: `CMakeLists.txt`, `CMakePresets.json`, `Code/Basedef.h`,
  `Code/storage/RecordCodec.cpp`, `Code/Basedef.cpp`,
  `Code/TMSrv/SendFunc.cpp`, `Code/TMSrv/Server.cpp`,
  `Code/TMSrv/_MSG_Action.cpp`, `Code/TMSrv/ProcessSecMinTimer.cpp`,
  `tests/tools/check_platform_dependencies.cmake`,
  `tests/tools/check_platform_dependencies.ps1`, and the build/test
  documentation.
- **Build**: new `x64-debug`/`x64-release` and
  `linux-x64-debug`/`linux-x64-release` presets plus the `x64-windows` and
  `x64-linux` vcpkg triplets; no new third-party dependency (`asio`, `catch2`,
  `libpq` and `tomlplusplus` are already in the manifest).
- **CI**: four new jobs in `.github/workflows/ci.yml`; the existing four jobs
  stay, for an eight-job matrix. The PostgreSQL integration job remains on
  Linux i386 Debug.
- **Runtime**: the x64 targets use native executable-relative paths, console
  handling and signals; no new server behavior. Windows x86 and Linux i386
  behavior is unchanged, and the Windows x64 release-tree copy is opt-in so it
  cannot overwrite the x86 release tree.
- **Compatibility**: wire format, ports, account/character/capsule record bytes
  and content-file formats remain unchanged.
- **Out of scope**: Windows-on-ARM, ARM64 Linux, macOS, BSD, non-x86 Linux,
  cross-compilation, container packaging, service-manager units and retiring
  the existing Windows x86 or Linux i386 targets.
