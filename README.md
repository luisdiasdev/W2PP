# W2PP

## About the Project

The W2PP is a project based on a decompilation from a Polly's Server Release for the game W2. The project is entirely developed in C/C++ and is built with CMake and vcpkg (see [Building from source](#building-from-source)).

Both servers are headless console applications: they open no window, need no desktop session and are operated with console commands or `Ctrl+C`/`SIGTERM` (see [Running the servers](#running-the-servers)).

We use the latest client build to connect this release.

We do not claim any copyrights, this project was created just for study purposes. All rights reserved to Hanbitsoft.

The initial code was created by Klafke and TheHouse and is maintained by an active community at the current moment.

## Building from source

The servers build with CMake and vcpkg on four targets: Windows x86 (Win32), Windows x64, Linux i386 (32-bit) and Linux x86_64. The legacy on-disk and on-wire layouts are pinned to the Win32 x86 ABI on every target, so the records and frames stay byte-identical across the 32-bit and 64-bit builds; any other platform or architecture (Windows on ARM, ARM64 Linux, macOS, BSD) fails configure with a clear message.

### Windows x86

Prerequisites:

* Visual Studio 2022 with the "Desktop development with C++" workload (v143 toolset and a Windows 10/11 SDK)
* CMake 3.25 or newer
* vcpkg, with the `VCPKG_ROOT` environment variable pointing at the vcpkg checkout (for example `C:\dev\vcpkg`)
* Docker Desktop (or another Docker-compatible runtime) for the PostgreSQL integration tests; the build itself does not need it

```powershell
$env:VCPKG_ROOT = "C:\dev\vcpkg"

# Debug
cmake --preset x86-debug
cmake --build --preset x86-debug
ctest --preset x86-debug

# Release
cmake --preset x86-release
cmake --build --preset x86-release
ctest --preset x86-release
```

Configure and build into `build/x86-<config>`. The executables are written to `build/x86-<config>/<Config>/` (`tmsrv.exe`, `dbsrv.exe`, `w2pp_tests.exe`). Run a subset of the tests with `ctest --preset x86-debug -R <regex>`.

### Windows x64

The Windows x64 presets use the same Visual Studio 2022 toolchain as the x86 presets plus the vcpkg `x64-windows` triplet, so they need no additional prerequisites.

```powershell
$env:VCPKG_ROOT = "C:\dev\vcpkg"

# Debug
cmake --preset x64-debug
cmake --build --preset x64-debug
ctest --preset x64-debug

# Release
cmake --preset x64-release
cmake --build --preset x64-release
ctest --preset x64-release
```

Configure and build into `build/x64-<config>` and run the executables from `build/x64-<config>/<Config>/`. Unlike the x86 presets, the x64 presets do **not** copy into `../release` by default, so an x64 build cannot overwrite the Win32 x86 executables and PDBs; pass `-DW2PP_RELEASE_ROOT=<path>` to copy into a prepared x64 tree.

### Linux i386

Prerequisites:

* A 32-bit toolchain and multilib C/C++ runtime: on Debian/Ubuntu, `gcc-multilib`, `g++-multilib` and `libc6-dev-i386`
* glibc 2.34 or newer (required for the 64-bit `time_t` used by the persisted structures)
* CMake 3.25 or newer plus Ninja (or Make)
* A bootstrapped vcpkg checkout (`bootstrap-vcpkg.sh`) with `VCPKG_ROOT` pointing at it
* Docker (or another Docker-compatible runtime) for the PostgreSQL integration tests; the build itself does not need it

```bash
export VCPKG_ROOT="$HOME/vcpkg"

# Debug
cmake --preset linux-x86-debug
cmake --build --preset linux-x86-debug
ctest --preset linux-x86-debug

# Release
cmake --preset linux-x86-release
cmake --build --preset linux-x86-release
ctest --preset linux-x86-release
```

The Linux presets select the vcpkg `x86-linux` triplet (with the community triplet overlay) and pass `-m32`. Configure and build into `build/linux-x86-<config>`; the executables are `tmsrv`, `dbsrv` and `w2pp_tests`. Configure fails with an actionable message when 32-bit multilib is missing or `time_t` is not 64-bit.

### Linux x86_64

Prerequisites:

* The host's native x86_64 GCC/Clang toolchain and C++ runtime (no multilib packages)
* CMake 3.25 or newer plus Ninja
* A bootstrapped vcpkg checkout with `VCPKG_ROOT` pointing at it
* Docker (or another Docker-compatible runtime) for the PostgreSQL integration tests; the build itself does not need it

```bash
export VCPKG_ROOT="$HOME/vcpkg"

# Debug
cmake --preset linux-x64-debug
cmake --build --preset linux-x64-debug
ctest --preset linux-x64-debug

# Release
cmake --preset linux-x64-release
cmake --build --preset linux-x64-release
ctest --preset linux-x64-release
```

The Linux x86_64 presets use Ninja, the native compiler and the vcpkg `x64-linux` triplet (no overlay). Configure and build into `build/linux-x64-<config>`; the executables are `tmsrv`, `dbsrv` and `w2pp_tests`. The release-tree copy is opt-in, as on i386.

Third-party dependencies (`asio`, `catch2`, `libpq`, `tomlplusplus`) are declared in `vcpkg.json` and pinned with `builtin-baseline` (`ec48c11eae9448c8c6e7739d93e06fa2433aa95f`), so no machine-global installs or floating SDK selections are used. `asio` is the standalone (no Boost) header-only build. `libpq` is the PostgreSQL client library used by DBSrv. `tomlplusplus` parses `settings.toml` and `runtime.toml` and is compiled header-only (see below). The BCrypt implementation is vendored under `third_party/bcrypt` (see its `README.md` and `LICENSE`) and built as the `w2pp_bcrypt` target.

To reproduce the Win32 x86 data layout on i386 Linux, project targets are compiled with `-malign-double` and `_TIME_BITS=64` + `_FILE_OFFSET_BITS=64`; Windows x64 and Linux x86_64 keep their native alignment. Layout-sensitive records use fixed-width integer fields instead of the platform width of `long`, so `Code/AbiGuards.h` pins the same header and record sizes and the layout-sensitive field offsets at compile time on all four targets, and a field that grew under LLP64/LP64 fails the build. Because the i386 `-malign-double` changes C++ type layouts, `tomlplusplus` is compiled from its headers with the project's flags (`TOML_HEADER_ONLY=1`) instead of linking the vcpkg static library, which is built with the default i386 ABI; mixing the two layouts makes the parser misread values such as every integer. Do not replace this with `target_link_libraries(... tomlplusplus::tomlplusplus)`.

On Windows x86, the post-build step also copies `tmsrv.exe` and `dbsrv.exe` into the legacy release tree (by default `../release/TMSRV/run` and `../release/DBSRV/run`), so they can be started next to the existing runtime data. Debug builds also copy the companion `.pdb` so a debugger can resolve symbols for the deployed binary. Override the destination with `-DW2PP_RELEASE_ROOT=<path>`, or set it to an empty value to disable the copy. Windows x64 and both Linux targets default to no copy: the build tree is the normal run location, and an explicit `-DW2PP_RELEASE_ROOT=<path>` enables the same post-build copy into a prepared tree.

### Database integration tests

The storage layer is tested against a real PostgreSQL 19 instance. `tests/db/docker-compose.yml` pins `postgres:19.0`, keeps its data on a tmpfs and exposes host port `55432`; the runners start it under a per-run Compose project, wait for the healthcheck, export `W2PP_TEST_DSN` and always remove the containers and volumes afterwards. A Docker-compatible runtime with the Compose v2 plugin must be running; check the prerequisites with `docker info` and `docker compose version`.

```powershell
# PowerShell (Windows)
tests/db/run_db_tests.ps1 -Command "& '.\build\x86-debug\Debug\w2pp_db_tests.exe'"
```

```bash
# POSIX (Linux host with Linux containers)
tests/db/run_db_tests.sh -- ./build/linux-x86-debug/w2pp_db_tests
```

Running `ctest --preset <preset>` includes the `db-integration` test, which invokes the matching runner for `w2pp_db_tests`. The stack uses `W2PP_DB_PORT` (default `55432`) when that port is busy. Hosts without a container runtime can configure with `-DW2PP_DB_TESTS=OFF`; configure then prints a status line and no database test is registered. Setting `W2PP_DB_TESTS=ON` without Docker also prints a status line and omits the test. Running `w2pp_db_tests` directly without `W2PP_TEST_DSN` exits with CTest's skip code `77`.

## Continuous integration

Every pull request, every push to `master` and every manual run validates the supported build matrix on hosted GitHub Actions runners:

| Host | Runner | Presets | Triplet |
| --- | --- | --- | --- |
| Windows x86 | `windows-2022` | `x86-debug`, `x86-release` | `x86-windows` |
| Windows x64 | `windows-2022` | `x64-debug`, `x64-release` | `x64-windows` |
| Linux i386 | `ubuntu-24.04` | `linux-x86-debug`, `linux-x86-release` | `x86-linux` |
| Linux x86_64 | `ubuntu-24.04` | `linux-x64-debug`, `linux-x64-release` | `x64-linux` |

Each of the eight combinations runs as its own job, so one failing host or configuration does not cancel the others. A job resolves `asio`, `catch2`, `libpq` and `tomlplusplus` from the pinned `vcpkg.json` baseline, configures, builds and runs the tests. The workflow uses read-only repository permissions and needs no secrets, so pull requests from forks run unchanged. The Linux i386 Debug job uploads its PostgreSQL test log when that step fails.

The normal test step excludes the `integration` label, so `dbsrv-loopback`, `tmsrv-smoke` and `posix-smoke` stay local because they need fixed ports or process timing. The Linux i386 Debug job additionally runs the `db-integration` suite after the non-integration suite with `ctest --preset linux-x86-debug -L db --output-on-failure`; it uses the Compose stack described in [Database integration tests](#database-integration-tests), so the runner needs Docker and the Compose plugin, but no service container, external database or secret. The other seven jobs keep the non-integration gate only.

The commands that reproduce a job are the ones from [Building from source](#building-from-source) with the integration label excluded and the release-tree copy disabled:

```powershell
$env:VCPKG_ROOT = "C:\dev\vcpkg"

cmake --preset x86-debug -DW2PP_RELEASE_ROOT=
cmake --build --preset x86-debug
ctest --preset x86-debug -LE integration --output-on-failure

cmake --preset x86-release -DW2PP_RELEASE_ROOT=
cmake --build --preset x86-release
ctest --preset x86-release -LE integration --output-on-failure

cmake --preset x64-debug -DW2PP_RELEASE_ROOT=
cmake --build --preset x64-debug
ctest --preset x64-debug -LE integration --output-on-failure

cmake --preset x64-release -DW2PP_RELEASE_ROOT=
cmake --build --preset x64-release
ctest --preset x64-release -LE integration --output-on-failure
```

```bash
export VCPKG_ROOT="$HOME/vcpkg"

cmake --preset linux-x86-debug -DW2PP_RELEASE_ROOT=
cmake --build --preset linux-x86-debug
ctest --preset linux-x86-debug -LE integration --output-on-failure
# The Linux i386 Debug job also runs the PostgreSQL suite (requires Docker + Compose):
ctest --preset linux-x86-debug -L db --output-on-failure

cmake --preset linux-x86-release -DW2PP_RELEASE_ROOT=
cmake --build --preset linux-x86-release
ctest --preset linux-x86-release -LE integration --output-on-failure

cmake --preset linux-x64-debug -DW2PP_RELEASE_ROOT=
cmake --build --preset linux-x64-debug
ctest --preset linux-x64-debug -LE integration --output-on-failure

cmake --preset linux-x64-release -DW2PP_RELEASE_ROOT=
cmake --build --preset linux-x64-release
ctest --preset linux-x64-release -LE integration --output-on-failure
```

The Linux i386 jobs install `gcc-multilib`, `g++-multilib` and `libc6-dev-i386` before configuring; every Linux job installs `ninja-build` and uses its runner's compiler, and the workflow caches the vcpkg binary archives per triplet so a cold run stays practical. The Linux i386 Debug job also needs a reachable Docker daemon with the Compose v2 plugin for the PostgreSQL step; the other jobs do not.

## Running the servers

Both executables are console applications. They open no window, need no desktop session, and change their working directory to the executable's folder, preserving the legacy layout (`../../Common`, `./account`, `./char`, `./Log`). The full runtime trees and startup requirements are documented in [docs/operations.md](docs/operations.md).

The x86 presets deploy into the legacy release tree; the Windows x64 and Linux builds run from their build tree (`build/x64-<config>/<Config>` and `build/linux-x64-<config>`) unless the build is configured with an explicit `W2PP_RELEASE_ROOT`.

Both servers read one `settings.toml` from the executable directory. Start from the repository template `settings.sample.toml`, copy it there as `settings.toml`, and validate it with `dbsrv --check-settings` / `tmsrv --check-settings`.

Ports are unchanged: TMSrv listens on game port `8281`, DBSrv on game-server `7514` and NP admin `8895`, the TMSrv -> DBSrv link uses `7514`, and the optional billing link uses `[tmsrv.billing]` in `settings.toml`.

```powershell
Set-Location <exe dir>
.\tmsrv.exe
.\dbsrv.exe
```

```bash
cd <exe dir>
./tmsrv
./dbsrv
```

Boot failures (missing base set, missing/invalid `settings.toml`, an address not in `[server_list]`, listener bind failure, both DB connect attempts failed) are written to the log and standard error, and the process exits non-zero. No modal dialog is shown.

Console commands are read only when stdin is a terminal; set `W2PP_FORCE_CONSOLE=1` to feed commands through a pipe in scripted runs.

| Server | Commands |
| --- | --- |
| TMSrv | `saveall`, `reboot`, `readguild`, `readguildname`, `readgameconfig`, `reloadmob`, `status`, `quit` |
| DBSrv | `readmobbase`, `status`, `quit` |

`quit`, `Ctrl+C`, `SIGINT` and `SIGTERM` share one graceful shutdown path: listeners stop, links close, pending data is flushed/closed, logs are flushed and the process exits successfully.

## Debugging with VS Code

`.vscode/` ships launch configurations for both servers. They run the copies in the release tree, which the `x86-debug` build refreshes together with the matching PDB:

1. Build with `Ctrl+Shift+B` (`cmake: build (x86-debug)`).
2. Pick `DBSrv (release tree)`, `TMSrv (release tree)`, or the `Servers: DBSrv + TMSrv` compound in Run and Debug, then press `F5`. Start DBSrv before TMSrv: if both DB connect attempts fail during boot, TMSrv exits.
3. `Attach to DBSrv` / `Attach to TMSrv` attach to an instance you started yourself from the release tree.

The launch configurations use the integrated terminal, so the console commands (`status`, `quit`, ...) keep working while debugging. If `W2PP_RELEASE_ROOT` was overridden, update the `program`/`cwd` paths in `.vscode/launch.json` accordingly.

The launch configurations target the Win32 x86 release tree. The `x64-debug`/`x64-release` tasks build and test the x64 binaries, which stay in the build tree; to debug an x64 build, point `program`/`cwd` at `build/x64-<config>/<Config>` (or configure the x64 preset with an explicit `W2PP_RELEASE_ROOT` and update the paths to that tree).

## Behavior differences from the legacy Win32 servers

The migration preserves the wire format and on-disk formats but intentionally changes the host behavior. These deviations are recorded for reviewers and operators in the [change release notes](openspec/changes/archive/2026-11-17-migrate-win32-to-asio/release-notes.md) and summarized here:

1. **No modal dialogs** — fatal boot errors log and exit non-zero; warnings log and continue.
2. **No window or menu** — operator actions are console commands or signals; status is text.
3. **Non-blocking reconnects** — the 200 ms DB retry spacing is preserved, but the event loop keeps running instead of stalling.
4. **Full receive buffer is a protocol violation** — the connection is closed instead of retrying a desynchronized stream.
5. **Checksum mismatch is rejected** — the frame is dropped and the connection closed instead of being delivered with an error flag.
6. **Send errors are observable** — queue-full and write failures are reported instead of silently returning success.
7. **Final frames flush before close** — queued frames are written for up to one second before the socket closes.
8. **`CurrentTime` is monotonic since boot** rather than exactly `timeGetTime`; comparisons are difference-based and `ClientTick` is opaque.
9. **Lower idle memory** — receive buffers are allocated on accept and the per-session send buffer is replaced by a frame queue.

## Content of W2PP Project

Here's a list with the content available in the actual project and what it means:

* TMSrv: Application to control connections, characters and world state (`Code/TMSrv`).
* DBSrv: Application to control accounts, chars and others (`Code/DBSrv`).
* Shared code: networking, host runtime and platform abstractions (`Code/net`, `Code/host`, `Code/platform`).
* Tests: Catch2 unit, integration and codec tests (`tests/`), built as the `w2pp_tests` target.
* Documentation: operations, protocol and platform notes (`docs/`) and change proposals/specs (`openspec/`).

## Things to do

* [X] Decompile the release from Polly's Server.
* [X] Stable release.
* [X] Remove all compile warnings.
* [ ] Fix all bugs.
* [ ] Expand the documentation.
* [ ] Continue organizing the project.
* [ ] ???

## General Public License

The code is under the [GNU GPL v3](https://www.gnu.org/licenses/gpl-3.0.html) license, so you can be feel free to study and contribute.

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.

## Helpful Links

* [Visual Studio 2022](https://visualstudio.microsoft.com/vs/)
* [Learn Git/Github](https://help.github.com/articles/good-resources-for-learning-git-and-github/)
* [Learn C/C++](http://www.learn-c.org/)
