# Tasks

## 1. Version source and `--version`

- [x] 1.1 Add `project(w2pp VERSION <major>.<minor>.<patch> LANGUAGES C CXX)` (keeping the current project name and languages) and verify `cmake --preset linux-x64-release` still configures and that `CMAKE_PROJECT_VERSION` appears in the cache
- [x] 1.2 Generate a `Version.h` with `configure_file` from a `Code/Version.h.in` template carrying the project version string, add its directory as an include path, and verify the header is written into the build tree and not into the source tree
- [x] 1.3 Handle `--version` in `Code/DBSrv/App.cpp` and `Code/TMSrv/App.cpp` before the `--check-settings` branch, printing the generated version and exiting `0`, and verify `build/linux-x64-release/dbsrv --version` and `tmsrv --version` print the same string with no settings file present
- [x] 1.4 Add a CTest case (or an existing-harness assertion) that runs both binaries with `--version` and asserts the output equals the configured version, and verify `ctest --preset linux-x64-release -R version` passes

## 2. Install rules and the release archive

- [x] 2.1 Add `install(TARGETS tmsrv)` → `TMSRV/run` and `install(TARGETS dbsrv)` → `DBSRV/run`, and verify `cmake --install build/linux-x64-release --prefix /tmp/w2pp-install` produces exactly those two binaries at those paths with no test executables
- [x] 2.2 Install `content-pack`, `dbimport` and `settings-migrate` into `bin/`, and verify all three run `--help`/their existing usage path from the installed prefix
- [x] 2.3 Install `settings.sample.toml` and a generated `share/w2pp-version.txt` into `share/`, and verify the packaged sample is byte-identical to the repository sample
- [x] 2.4 Add the CPack `TGZ` configuration with `CPACK_PACKAGE_FILE_NAME` = `w2pp-<version>-linux-x64`, one top-level directory, and verify `cpack` in `build/linux-x64-release` produces that archive name
- [x] 2.5 Verify the archive contains no `settings.toml`, `runtime.toml`, log file, database dump, content pack, credential or absolute build path (`grep -r` over the unpacked tree for the build directory), and that unpacking plus `--version` works with no other files
- [x] 2.6 Confirm the Windows x64 presets are unaffected: configure and build `windows-x64-debug` with no `W2PP_RELEASE_ROOT`, and verify no archive target runs and the build tree is the only output

## 3. Service and rotation assets

- [x] 3.1 Add `environments/linux/systemd/dbsrv.service` with the working directory, `User`/`Group`, `KillSignal=SIGTERM`, `TimeoutStopSec`, `Restart`, start limits and the `ExecStartPre` check modes, and verify `systemd-analyze verify dbsrv.service` passes on the WSL host
- [x] 3.2 Add `environments/linux/systemd/tmsrv@.service` as a template with `After=`/`Wants=dbsrv.service`, per-instance run directory selection and the same hardening, and verify `systemd-analyze verify tmsrv@0-0.service` passes
- [x] 3.3 Add `environments/linux/systemd/dbsrv.env.example` (keys, no values) and reference `/etc/w2pp/dbsrv.env` from the unit; verify the unit starts with the password only from that file and that nothing writes a credential into `settings.toml`
- [x] 3.4 Add `environments/linux/scripts/log-retention.sh` plus the `w2pp-logretention.service`/`.timer` pair that compresses closed files older than a day and deletes anything older than `W2PP_LOG_RETENTION_DAYS` (14 by default) for `Log/`, `DayLog/`, `chat_log/` and `item_log/`, leaving the active file untouched, and verify against a scratch tree that today's file survives, an older file is compressed, a file past the window is deleted, and an invalid retention value exits non-zero
- [x] 3.5 Add the documented install step (a small `environments/linux/install.sh` rendering `W2PP_ROOT` into the units, copying binaries and installing the unit and logrotate files) and verify a run against a scratch root produces units whose paths match that root
- [x] 3.6 Package the systemd and logrotate files into the archive (and keep `environments/linux` as the source of truth); verify the archive contains them at the documented paths

## 4. Release publishing from CI

- [x] 4.1 Add a tag-gated release job to `.github/workflows/ci.yml` (`if: startsWith(github.ref, 'refs/tags/v')`, self-contained so a documentation-only tag still publishes) that configures, builds, runs `ctest -LE integration` and packages the Linux x86_64 Release configuration, with the vcpkg resolution moved to a composite action shared with the matrix; verify by inspection that no validation job's permissions change and that the job requests `contents: write` only on that job
- [ ] 4.2 Publish the archive and a generated checksum file to the GitHub Release for the tag through the REST API with the job token (no `gh` CLI, no third-party action, re-runs replace an asset of the same name), and verify a dry run on a throwaway tag attaches both assets
- [x] 4.3 Add a guard that fails the release job when the tag (`v<version>`) and the configured project version differ, and verify the job fails on a deliberately mismatched tag without publishing
- [x] 4.4 Gate the artifact on the dynamic dependency check (`readelf -d` shows only `libstdc++`, `libm`, `libgcc_s` and `libc`, and no RPATH/RUNPATH), and verify the job fails when a known library is added to the observed dependencies

## 5. Deployment documentation

- [x] 5.1 Add `docs/deployment-linux.md` covering prerequisites (packages including the libpq runtime), download and checksum verification, runtime tree layout, `settings.toml`/`[server_list]`/`tmsrv.local_ip` setup for a public host, content migration and `dbimport` pointers, service account creation, enabling the units, and the verify steps (`--version`, `--check-settings`, `--check-content`, listener check, `systemctl status`)
- [x] 5.2 Document the network posture (`8281` exposed, `7514` local or trusted, `8895` not exposed, empty `admin_ips`) and verify the documented commands reproduce it on the WSL host
- [x] 5.3 Document upgrade and rollback (stop order, binary copy with `.prev`, version check, schema-contract refusal as the rollback signal) and verify the sequence against the WSL host using two consecutively packaged payloads
- [x] 5.4 Document the FIFO + `W2PP_FORCE_CONSOLE=1` procedure for reload commands and note that the default units do not enable it; verify one reload command succeeds through the FIFO while the unit runs
- [x] 5.5 Update `docs/operations.md` (packaging/version/deploy links, log rotation note) and `README.md` (Linux deployment section), and verify `openspec validate --specs` and the doc links resolve

## 6. Integration verification

- [ ] 6.1 Verify the full flow on the WSL host: build `linux-x64-release`, package, install into a scratch root, start both units with a real PostgreSQL and a migrated fixture content root, confirm the DB link and the `8281` listener, then stop with `SIGTERM` and confirm exit `0` and rotated logs
- [x] 6.2 Add an integration script that unpacks the archive into a clean container (`ubuntu:24.04`) with only the documented packages, runs `--version`, `--check-settings` and `--check-content`, and verify it passes locally with Docker and is skipped (CTest skip `77`) when no container runtime is available
- [x] 6.3 Run `ctest --preset linux-x64-debug -LE integration` and `ctest --preset linux-x64-release -LE integration`, verify `platform-dependency-check` and `legacy-surface-check` still pass, and confirm the `posix-smoke` test still passes with the packaged layout
- [x] 6.4 Verify `windows-x64-debug` and `windows-x64-release` still configure, build and pass `ctest -LE integration` on the Windows host, documenting any host limitation instead of weakening a check
