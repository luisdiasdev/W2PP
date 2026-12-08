# Deploying W2PP on Linux x86_64

This is the operator procedure for running DBSrv and TMSrv as systemd services
on a Linux x86_64 host, installed from the release archive published on GitHub.
Behavior details of the servers themselves are in
[operations.md](operations.md); this document covers packaging, layout, services,
network posture, upgrades and rollback.

Containers, Kubernetes and the NP admin tool are out of scope. The admin
listener stays bound but must not be exposed (see
[Network posture](#network-posture)).

## What the archive contains

A release archive is published for every `v<major>.<minor>.<patch>` tag and is
built from the Linux x86_64 Release configuration:

```
w2pp-<version>-linux-x64/
  install.sh                        # installs this payload into a runtime root
  bin/tmsrv                         # game server
  bin/dbsrv                         # DB server
  bin/content-pack                  # legacy content converter
  bin/dbimport                      # legacy account/char import
  bin/settings-migrate              # legacy settings conversion
  share/settings.sample.toml        # documented settings template
  share/w2pp-version.txt            # payload version
  systemd/dbsrv.service
  systemd/tmsrv@.service
  systemd/dbsrv.env.example
```

Tags with a pre-release suffix (`v1.0.0-rc1`) publish the same archive as a
GitHub pre-release, which is useful for validating the pipeline without claiming
a stable version. The version inside the archive always matches the tag's base
version.

The archive never contains `settings.toml`, a runtime overrides document, logs,
content packs, database dumps or credentials. There is no log-rotation script or
timer: the servers rotate and prune their own files. The servers link PostgreSQL and OpenSSL
statically, so no database client package is required; only the C++ runtime and
glibc are used from the host.

## Prerequisites

- Linux x86_64 with systemd, a POSIX shell, `curl` and `sha256sum`
- PostgreSQL 19 reachable from the host (a local instance is the default; the
  repository's `environments/docker/docker-compose.yml` is a production-ready
  Compose stack if you want one)
- A legacy content tree to migrate **or** a prepared content pack (see
  [Content](#content))
- Root or `sudo` for the service account, unit installation and `/etc/w2pp`

## 1. Download and verify

```bash
version=1.0.0
base="https://github.com/<owner>/<repo>/releases/download/v${version}"
curl -fLO "${base}/w2pp-${version}-linux-x64.tar.gz"
curl -fLO "${base}/w2pp-${version}-linux-x64.tar.gz.sha256"
sha256sum -c "w2pp-${version}-linux-x64.tar.gz.sha256"
tar xzf "w2pp-${version}-linux-x64.tar.gz"
cd "w2pp-${version}-linux-x64"
```

A checksum mismatch means the download is corrupt or truncated; do not install
it. `--version` on any binary in the unpacked tree must print the same version
as the archive name (`share/w2pp-version.txt` carries it too).

## 2. Runtime tree

Each server resolves the runtime root as the parent of its own directory, so
the binaries live in `<root>/bin` and everything they read or write sits beside
it. The documented default root is `/opt/w2pp`:

```
/opt/w2pp/
  bin/
    tmsrv   dbsrv   content-pack   dbimport   settings-migrate
  settings.toml          # operator-owned; created from share/settings.sample.toml
  dbsrv.runtime.toml     # server-owned overrides (written by DBSrv)
  tmsrv.runtime.toml     # server-owned overrides (written by TMSrv)
  data/
    manifest.toml   effects.toml items.toml ...  maps/   client/
  logs/
    dbsrv-server-YYYYMMDD.log   tmsrv-server-YYYYMMDD.log   ...
  share/
  .staged/<version>/     # unpacked payloads kept for rollback (optional)
```

`logs/` and the two runtime overrides files are the only writable paths for the
service account; `data/` and `settings.toml` stay read-only to the servers
(`ProtectSystem=strict` and `ReadWritePaths` in the units enforce this).
`install.sh` creates `bin/`, `data/` and `logs/`; the servers also create
`logs/` when it is missing.

## 3. Service account

```bash
sudo useradd --system --home-dir /opt/w2pp --shell /usr/sbin/nologin w2pp
```

If the account must read a mounted content root, add it to a group with read
access rather than widening the root's permissions.

## 4. Content

The servers read a versioned pack from `[content] root`, which defaults to
`data` relative to the runtime root (that is `/opt/w2pp/data`). Legacy files are
never read at runtime; convert them once:

```bash
# from a copy of the legacy tree
sudo -u w2pp /opt/w2pp/bin/content-pack migrate \
  --source /srv/legacy/w2 --output /opt/w2pp/data --dry-run
sudo -u w2pp /opt/w2pp/bin/content-pack migrate \
  --source /srv/legacy/w2 --output /opt/w2pp/data
sudo -u w2pp /opt/w2pp/bin/content-pack verify \
  --source /srv/legacy/w2 --content /opt/w2pp/data
sudo -u w2pp /opt/w2pp/bin/content-pack lint --content /opt/w2pp/data
```

Content ownership is up to you; `/opt/w2pp/data` must be readable by `w2pp`.
See [operations.md](operations.md#content-packs) for the pack set, reload
behavior and the map sidecars.

## 5. Database

DBSrv applies pending migrations and requires a completed import before it
starts listening, so import first. The password comes from the environment:

```bash
export PGHOST=127.0.0.1 PGPORT=5432 PGDATABASE=w2pp PGUSER=w2pp
export W2PP_PG_PASSWORD='<password>'

# new store, no legacy data
sudo -E /opt/w2pp/bin/dbimport --empty

# or from a legacy account/char/capsule tree
sudo -E /opt/w2pp/bin/dbimport --root /opt/w2pp \
  --source /srv/legacy/w2/DBSRV/run --report /tmp/import-report.txt
```

`dbimport` connects, applies migrations, verifies the schema contract and then
imports. Re-running it is safe; `--replace` overwrites rows that differ.
Guild files are imported separately with `--guild-state <dir>`.

## 6. Settings

Both servers read one `<root>/settings.toml`, so one document configures the
pair. Start from the sample and edit it:

```bash
sudo -u w2pp cp /opt/w2pp/share/settings.sample.toml /opt/w2pp/settings.toml
```

For a public host, the values that matter are:

```toml
[[server_list.groups]]
# The machine's own LAN address; DBSrv selects the group whose address matches
# one of the host's local IPv4 addresses (127.0.0.1 always counts as local).
address = "203.0.113.10"
game_servers = ["203.0.113.10"]

[tmsrv]
# Must be the address clients connect to; 127.0.0.1 only accepts local clients.
local_ip = "203.0.113.10"

[dbsrv]
# NP admin is being retired: an empty list admits no admin address.
admin_ips = []

[content]
root = "data"
manifest = "manifest.toml"

[logs]
keep_days = 14
max_file_mb = 64
```

Leave the PostgreSQL password out: it belongs in the service environment (next
step). Validate before starting a listener:

```bash
/opt/w2pp/bin/dbsrv --check-settings
/opt/w2pp/bin/tmsrv --check-settings
/opt/w2pp/bin/dbsrv --check-content
/opt/w2pp/bin/tmsrv --check-content
```

## 7. Install the payload

```bash
sudo sh ./install.sh --root /opt/w2pp --user w2pp
```

The script copies the binaries and CLIs into `<root>/bin` (keeping the previous
pair as `tmsrv.prev`/`dbsrv.prev`), creates `<root>/data` and `<root>/logs`,
renders `@W2PP_ROOT@` in the units for the chosen root, installs them into
`/etc/systemd/system`, installs the example environment file and reloads
systemd. It never touches `settings.toml`, the runtime overrides files, logs, content or the
database. Useful options: `--payload <dir>`, `--unit-dir <dir>`,
`--env-dir <dir>`, `--dry-run`.

Then write the database password where only the service account can read it:

```bash
sudo install -m 0600 -o root -g w2pp /dev/null /etc/w2pp/dbsrv.env
echo 'W2PP_PG_PASSWORD=<password>' | sudo tee /etc/w2pp/dbsrv.env >/dev/null
```

## 8. Enable and start

```bash
sudo systemctl enable --now w2pp-logretention.timer
sudo systemctl enable --now dbsrv.service
sudo systemctl enable --now tmsrv@0-0.service
```

DBSrv starts first (`tmsrv@` has `After=`/`Wants=dbsrv.service`), so the DB link
connects on the first attempt. Both units run the two check modes in
`ExecStartPre`, so a bad document or pack fails the unit instead of binding a
listener.

## 9. Verify

```bash
/opt/w2pp/bin/dbsrv --version          # must match the archive name
systemctl status dbsrv.service tmsrv@0-0.service
journalctl -u dbsrv.service -n 20 --no-pager
ss -lntp | grep -E '8281|7514|8895'
tail -n 20 /opt/w2pp/logs/tmsrv-server-*.log
```

A healthy start logs the listener line (`sys,game listener <ip>:8281 db
<ip>:7514`) and the content version. A client connection adds `sys,accept` and
`sys,login`. If no `sys,accept` appears, the connection never reached the
process: check `[server_list]`, `tmsrv.local_ip` and the firewall.

## Network posture

| Port | Owner | Bind address | Exposure |
| --- | --- | --- | --- |
| `8281/tcp` | TMSrv | `tmsrv.local_ip` | Public: game clients connect here |
| `7514/tcp` | DBSrv | `0.0.0.0` (all interfaces) | Local or explicitly trusted game servers only |
| `8895/tcp` | DBSrv admin | `0.0.0.0` (all interfaces) | Never exposed; the NP tool is being retired, keep `admin_ips = []` |

TMSrv binds the address from `settings.toml`, but DBSrv always binds every
interface: its DB link and admin port are compile-time constants with a fixed
`0.0.0.0` bind, and no setting narrows them. The firewall is therefore
mandatory, not optional: without it both DB ports are reachable from the
network. `admin_ips` only decides which addresses the admin protocol answers,
and an empty list admits none.

Because the DB link and the admin listener cannot be moved, restrict them with
the firewall instead:

```bash
# nftables example
sudo nft add rule inet filter input tcp dport 8281 accept
sudo nft add rule inet filter input ip saddr 127.0.0.1 tcp dport 7514 accept
sudo nft add rule inet filter input tcp dport 8895 drop
sudo nft add rule inet filter input tcp dport 7514 drop
```

`ufw` equivalent: `ufw allow 8281/tcp`, and leave `7514`/`8895` closed. Do not
publish `8895` even if the admin tool is still in use locally; `admin_ips`
already limits it to the listed addresses.

## Logs and retention

Each server writes its own dated files under `<root>/logs/` as
`<instance>-<sink>-YYYYMMDD.log`, where the instance is `dbsrv` or `tmsrv` and
the sink is `server`, `day`, `chat` or `item`. The file is appended for the
whole day and rolls over on the date change or into a `.N` continuation file
when it reaches `[logs] max_file_mb`. The servers create `logs/` when it is
missing.

Retention runs inside the server that owns the handle: closed files older than
`[logs] keep_days` are deleted when the day changes. Nothing compresses the
history, and the deployment ships no rotation script, unit or timer. Set the
window in `settings.toml`:

```toml
[logs]
keep_days = 30
max_file_mb = 64
```

`ReadWritePaths` in the units is limited to `<root>/logs` and the process's own
`<root>/<server>.runtime.toml`, so a mistyped log directory fails the unit
instead of silently discarding lines.

## Console commands while the service runs

The units run without a terminal, so the console reader is off. Reload commands
(`readguildname`, `reloadmob`, `reloadmobmerchant`, `readmobbase`,
`reloadsecurity`, `exportguildchamp`, `status`) are available through a FIFO:

```bash
sudo mkdir -p /run/w2pp
sudo mkfifo -m 0600 /run/w2pp/tmsrv.fifo
sudo chown w2pp:w2pp /run/w2pp/tmsrv.fifo

sudo systemctl edit tmsrv@0-0.service
# [Service]
# Environment=W2PP_FORCE_CONSOLE=1
# StandardInput=file:/run/w2pp/tmsrv.fifo

sudo systemctl restart tmsrv@0-0.service
echo status | sudo tee /run/w2pp/tmsrv.fifo
echo reloadmob | sudo tee /run/w2pp/tmsrv.fifo
```

The FIFO must exist before the restart because `StandardInput=file:` cannot
create it. Do not use this for `quit`; stop the unit with `systemctl stop` so
systemd tracks the exit.

## Upgrade

```bash
cd "w2pp-<new-version>-linux-x64"
/opt/w2pp/bin/dbsrv --version            # confirm what is installed now
sudo systemctl stop tmsrv@0-0.service
sudo systemctl stop dbsrv.service
sudo sh ./install.sh --root /opt/w2pp --user w2pp
sudo systemctl start dbsrv.service
sudo systemctl start tmsrv@0-0.service
/opt/w2pp/bin/dbsrv --version            # must match the new archive name
```

Only the binaries, CLIs and units change; settings, logs, content and the
database are untouched. If the new build requires a schema contract the
database does not provide, DBSrv refuses to start with the existing diagnostic
and TMSrv never starts because of the ordering — that refusal is the rollback
signal.

## Rollback

```bash
sudo systemctl stop tmsrv@0-0.service
sudo systemctl stop dbsrv.service
sudo install -m 0755 /opt/w2pp/bin/dbsrv.prev /opt/w2pp/bin/dbsrv
sudo install -m 0755 /opt/w2pp/bin/tmsrv.prev /opt/w2pp/bin/tmsrv
sudo systemctl start dbsrv.service
sudo systemctl start tmsrv@0-0.service
/opt/w2pp/bin/dbsrv --version
```

A binary-only rollback needs no database or content step unless the release
notes say the schema changed. Keep the previous archive in `.staged/` if you
want to replay its units and CLIs too.

## A second game server

Instance identity lives in configuration, not in the payload:

1. Give the new instance its own runtime root, for example `/opt/w2pp-2`, with
   its own `settings.toml` (a different `tmsrv.local_ip`), `data/` and `logs/`.
   Share or replicate `data/` so the pack set is identical.
2. Add its LAN address to the group's `game_servers` in **both** hosts'
   `[server_list]`.
3. Add a drop-in for the instance that overrides the paths:

```bash
sudo systemctl edit tmsrv@0-1.service
# [Service]
# WorkingDirectory=/opt/w2pp-2
# ExecStartPre=/opt/w2pp-2/bin/tmsrv --check-settings
# ExecStartPre=/opt/w2pp-2/bin/tmsrv --check-content
# ExecStart=/opt/w2pp-2/bin/tmsrv
# ReadWritePaths=/opt/w2pp-2/logs /opt/w2pp-2/tmsrv.runtime.toml
```

Two instances cannot share one runtime root: `[tmsrv] local_ip` selects the
server group by matching the host's local addresses, so both would select the
same slot, and they would share one overrides document and one set of log file
names.

Two instances that resolve to the same group slot are detected by the startup
check of the slot's address: the server that does not own the address logs the
server-list mismatch and exits non-zero.

## Troubleshooting

| Symptom | Cause and fix |
| --- | --- |
| Unit fails immediately, journal shows a settings diagnostic | `--check-settings` rejected the document; the message names the file, key and accepted range. |
| Unit fails with a content diagnostic | Missing `data/manifest.toml`, unreadable pack or a failed hash check; re-run `content-pack` (and `--check-content`). |
| `err,db link: ...` in the TMSrv log | DBSrv is not listening yet or `7514` is blocked. Start `dbsrv.service` first; the server keeps the connection after the retry ladder gives up only until restart. |
| DBSrv exits with a schema contract or import error | Run `dbimport` against the same database and settings; a newer binary may require a newer contract. |
| No files under `logs/` | The log directory was missing or unwritable; `install.sh` creates `<root>/logs`, otherwise create it and restart. The servers report an unwritable directory instead of dropping lines. |
| Client sees "connecting" and no `sys,accept` | Firewall, `tmsrv.local_ip` set to `127.0.0.1`, or the client address missing from `game_servers`. |
| `dbsrv` cannot connect | `/etc/w2pp/dbsrv.env` missing, wrong mode (must be readable by systemd before privileges drop) or wrong password; test with `W2PP_PG_PASSWORD=... dbsrv --check-settings` is not enough — start it once in the foreground. |
