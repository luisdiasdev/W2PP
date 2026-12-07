#!/usr/bin/env bash
# Container smoke test: proves the packaged payload runs on a clean host.
#
# The archive is unpacked on the host into a scratch runtime root, migrated
# fixture content is placed at <root>/Common, and a stock ubuntu:24.04 container
# then runs the version query and both preflight check modes from the mounted
# tree. Nothing is installed inside the container, so a new shared dependency or
# a missing system library fails here instead of at the operator.
#
# Skips (CTest 77) when the archive has not been packaged, when the content
# fixtures cannot be migrated, or when no container runtime is available.

set -u

ARCHIVE=""
SOURCE_DIR=""

while [ $# -gt 0 ]; do
	case "$1" in
		--archive) ARCHIVE="$2"; shift 2 ;;
		--source-dir) SOURCE_DIR="$2"; shift 2 ;;
		*) echo "unknown argument: $1" >&2; exit 2 ;;
	esac
done

if [ -z "$ARCHIVE" ] || [ -z "$SOURCE_DIR" ]; then
	echo "usage: $0 --archive <release tar.gz> --source-dir <repo>" >&2
	exit 2
fi

if [ ! -f "$ARCHIVE" ]; then
	echo "skip: $ARCHIVE does not exist (run cpack in the build directory first)" >&2
	exit 77
fi

if ! command -v docker >/dev/null 2>&1 || ! docker info >/dev/null 2>&1; then
	echo "skip: no reachable container runtime" >&2
	exit 77
fi

ROOT="$(mktemp -d "${TMPDIR:-/tmp}/w2pp-container.XXXXXX")" || exit 2
cleanup() { rm -rf "$ROOT"; }
trap cleanup EXIT INT TERM

fail() {
	echo "FAIL: $*" >&2
	exit 1
}

pass() { echo "ok - $*"; }

# --- unpack the payload -----------------------------------------------------

mkdir -p "$ROOT/root" "$ROOT/unpack"
tar xzf "$ARCHIVE" -C "$ROOT/unpack" || fail "cannot unpack $ARCHIVE"

PAYLOAD="$(find "$ROOT/unpack" -maxdepth 1 -mindepth 1 -type d | head -n1)"
[ -n "$PAYLOAD" ] || fail "the archive has no top-level directory"

for server in TMSRV DBSRV; do
	mkdir -p "$ROOT/root/$server/run"
	cp "$PAYLOAD/$server/run/$(echo "$server" | tr 'A-Z' 'a-z')" \
		"$ROOT/root/$server/run/"
	chmod 0755 "$ROOT/root/$server/run/$(echo "$server" | tr 'A-Z' 'a-z')"
done

# --- settings and content ---------------------------------------------------

for server in TMSRV DBSRV; do
	cat > "$ROOT/root/$server/run/settings.toml" <<'TOML'
config_version = 1

[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
admin_ips = []

[tmsrv]
local_ip = "127.0.0.1"
TOML
done

if ! bash "$SOURCE_DIR/tests/fixtures/content/prepare_legacy_source.sh" "$ROOT/legacy" > /dev/null 2>&1; then
	echo "skip: the content fixtures are not available" >&2
	exit 77
fi

if ! "$PAYLOAD/bin/content-pack" migrate --source "$ROOT/legacy" \
	--output "$ROOT/root/Common/content" > "$ROOT/migrate.log" 2>&1; then
	echo "skip: content migration failed (see $ROOT/migrate.log)" >&2
	exit 77
fi

# --- run inside the stock image --------------------------------------------

run_in_container() {
	docker run --rm -v "$ROOT/root:/w2pp:ro" ubuntu:24.04 sh -c "$1"
}

version="$(run_in_container '/w2pp/TMSRV/run/tmsrv --version')" ||
	fail "tmsrv --version failed in ubuntu:24.04"
[ "$version" = "tmsrv $(cat "$PAYLOAD/share/w2pp-version.txt" | sed 's/^w2pp //')" ] ||
	fail "unexpected version output: $version"
pass "ubuntu:24.04 runs the packaged tmsrv ($version)"

run_in_container '/w2pp/DBSRV/run/dbsrv --version' > /dev/null ||
	fail "dbsrv --version failed in ubuntu:24.04"
pass "ubuntu:24.04 runs the packaged dbsrv"

run_in_container 'cd /w2pp/TMSRV/run && /w2pp/TMSRV/run/tmsrv --check-settings' > /dev/null ||
	fail "tmsrv --check-settings failed in ubuntu:24.04"
run_in_container 'cd /w2pp/DBSRV/run && /w2pp/DBSRV/run/dbsrv --check-settings' > /dev/null ||
	fail "dbsrv --check-settings failed in ubuntu:24.04"
pass "both preflight settings checks pass on a clean image"

run_in_container 'cd /w2pp/TMSRV/run && /w2pp/TMSRV/run/tmsrv --check-content' > /dev/null ||
	fail "tmsrv --check-content failed in ubuntu:24.04"
run_in_container 'cd /w2pp/DBSRV/run && /w2pp/DBSRV/run/dbsrv --check-content' > /dev/null ||
	fail "dbsrv --check-content failed in ubuntu:24.04"
pass "both preflight content checks pass on a clean image"

echo "container payload checks passed"
