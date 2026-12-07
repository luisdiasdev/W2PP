#!/bin/sh
# Installs one unpacked W2PP release payload into a runtime root and renders the
# systemd units for that root.
#
# The runtime root is persistent: settings.toml, runtime.toml, the log
# directories, the content root and the database are never touched. Only the
# binaries are replaced, and the previous pair is kept as <binary>.prev for a
# binary-only rollback.
#
# usage: install.sh [options]
#
#   --root <dir>       runtime root (default: /opt/w2pp)
#   --payload <dir>    unpacked release payload (default: this script's directory)
#   --user <name>      service account (default: w2pp)
#   --unit-dir <dir>   unit install directory (default: /etc/systemd/system)
#   --dry-run          print the operations without changing anything
#   --help             show this text
#
# See docs/deployment-linux.md for the surrounding steps (content migration,
# database import, settings, firewall).

set -eu

root=/opt/w2pp
user=w2pp
unit_dir=/etc/systemd/system
env_dir=/etc/w2pp
payload=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
dry_run=no

usage()
{
	cat <<'EOF'
usage: install.sh [options]

  --root <dir>       runtime root (default: /opt/w2pp)
  --payload <dir>    unpacked release payload (default: this script's directory)
  --user <name>      service account (default: w2pp)
  --unit-dir <dir>   unit install directory (default: /etc/systemd/system)
  --env-dir <dir>    service environment directory (default: /etc/w2pp)
  --dry-run          print the operations without changing anything
  --help             show this text
EOF
}

while [ $# -gt 0 ]; do
	case "$1" in
		--root) root=$2; shift 2 ;;
		--payload) payload=$2; shift 2 ;;
		--user) user=$2; shift 2 ;;
		--unit-dir) unit_dir=$2; shift 2 ;;
		--env-dir) env_dir=$2; shift 2 ;;
		--dry-run) dry_run=yes; shift ;;
		--help | -h) usage; exit 0 ;;
		*) echo "install.sh: unknown argument '$1'" >&2; usage >&2; exit 2 ;;
	esac
done

run()
{
	if [ "$dry_run" = yes ]; then
		echo "+ $*"
	else
		"$@"
	fi
}

copy_previous()
{
	# Keep the binary the runtime tree is running now so a rollback is a copy
	# back, not a rebuild.
	if [ -f "$1" ]; then
		run cp -p "$1" "$1.prev"
	fi
}

echo "payload: $payload"
echo "runtime root: $root"
echo "service account: $user"

if [ ! -d "$payload/TMSRV/run" ] || [ ! -d "$payload/DBSRV/run" ]; then
	echo "install.sh: '$payload' does not look like a W2PP payload" >&2
	exit 2
fi

# --- runtime tree -----------------------------------------------------------

run mkdir -p "$root/bin" "$root/share" "$root/Common"

for srv in TMSRV DBSRV; do
	# The servers open their dated log files with a plain fopen and never
	# create the directories, so a missing ./Log silently discards every log
	# line. Create the legacy four here, for both servers.
	run mkdir -p "$root/$srv/run/Log" "$root/$srv/run/DayLog" \
		"$root/$srv/run/chat_log" "$root/$srv/run/item_log"

	binary=$(printf '%s' "$srv" | tr '[:upper:]' '[:lower:]')
	copy_previous "$root/$srv/run/$binary"
	run install -m 0755 "$payload/$srv/run/$binary" "$root/$srv/run/$binary"
done

if [ -d "$payload/bin" ]; then
	for tool in "$payload"/bin/*; do
		[ -f "$tool" ] || continue
		run install -m 0755 "$tool" "$root/bin/$(basename -- "$tool")"
	done
fi

if [ -f "$payload/share/settings.sample.toml" ]; then
	run install -m 0644 "$payload/share/settings.sample.toml" \
		"$root/share/settings.sample.toml"
fi

if [ -f "$payload/share/w2pp-version.txt" ]; then
	run install -m 0644 "$payload/share/w2pp-version.txt" \
		"$root/share/w2pp-version.txt"
fi

# --- units ------------------------------------------------------------------

if [ ! -d "$unit_dir" ]; then
	echo "install.sh: unit directory '$unit_dir' does not exist" >&2
	exit 2
fi

for unit in "$payload"/systemd/*.service "$payload"/systemd/*.timer; do
	[ -f "$unit" ] || continue
	name=$(basename -- "$unit")
	rendered=$(mktemp)
	sed "s|@W2PP_ROOT@|$root|g" "$unit" > "$rendered"
	run install -m 0644 "$rendered" "$unit_dir/$name"
	run rm -f "$rendered"
done

if [ -f "$payload/systemd/dbsrv.env.example" ]; then
	if run mkdir -p "$env_dir"; then
		run install -m 0640 "$payload/systemd/dbsrv.env.example" \
			"$env_dir/dbsrv.env.example"
	else
		echo "install.sh: could not create '$env_dir'; install the environment example by hand" >&2
	fi
	# Never overwrite an existing credential file.
	if [ ! -f "$env_dir/dbsrv.env" ]; then
		echo "next: write $env_dir/dbsrv.env (mode 0600 root:$user) with W2PP_PG_PASSWORD"
	fi
fi

# --- ownership --------------------------------------------------------------

if [ "$dry_run" = no ] && [ "$(id -u)" = 0 ] && id "$user" >/dev/null 2>&1; then
	chown -R "$user:$user" "$root/TMSRV/run" "$root/DBSRV/run"
fi

if [ "$dry_run" = no ] && command -v systemctl >/dev/null 2>&1; then
	systemctl daemon-reload || true
fi

cat <<EOF

Installed $(cat "$payload/share/w2pp-version.txt" 2>/dev/null || echo 'w2pp') into $root.

Next steps:
  1. Put the shared content root in $root/Common (manifest at $root/Common/content/manifest.toml).
  2. Create $root/DBSRV/run/settings.toml and $root/TMSRV/run/settings.toml from
     $root/share/settings.sample.toml, with this host's address in [server_list]
     and tmsrv.local_ip.
  3. Write /etc/w2pp/dbsrv.env with W2PP_PG_PASSWORD and set mode 0600.
  4. Verify: $root/DBSRV/run/dbsrv --check-settings && $root/TMSRV/run/tmsrv --check-settings
  5. systemctl enable --now dbsrv.service tmsrv@0-0.service w2pp-logretention.timer
EOF
