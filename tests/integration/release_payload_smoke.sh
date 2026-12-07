#!/usr/bin/env bash
# Release payload smoke test: proves the packaged artifact is deployable.
#
# 1. Unpacks the release archive into a scratch directory.
# 2. Installs it with install.sh into a scratch runtime root and checks that the
#    units carry that root (no @W2PP_ROOT@ placeholder left).
# 3. Checks the packaged version file against `--version`.
# 4. Migrates the fixture content and marks the database as an empty store.
# 5. Starts both servers from the installed run directories with the database
#    password taken from an environment file only, and shuts them down with
#    SIGTERM, which must exit 0.
# 6. Runs the packaged log retention script and checks compression and pruning.
#
# The archive is produced with `cpack` in the build directory, so this test is
# skipped (CTest 77) when it has not been built or when no database is
# configured. Run it through tests/db/run_db_tests.sh to get one.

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

if [ -z "${W2PP_PG_HOST:-}" ]; then
	echo "skip: PostgreSQL is not configured (run through tests/db/run_db_tests.sh)" >&2
	exit 77
fi

ROOT="$(mktemp -d "${TMPDIR:-/tmp}/w2pp-payload.XXXXXX")" || exit 2
RUNTIME="$ROOT/opt"
DBSRV_PID=""
TMSRV_PID=""

cleanup() {
	trap - EXIT INT TERM
	for pid in "$TMSRV_PID" "$DBSRV_PID"; do
		if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
			kill -TERM "$pid" 2>/dev/null || true
			tries=0
			while kill -0 "$pid" 2>/dev/null && [ "$tries" -lt 50 ]; do
				sleep 0.1
				tries=$((tries + 1))
			done
			kill -KILL "$pid" 2>/dev/null || true
			wait "$pid" 2>/dev/null || true
		fi
	done
	rm -rf "$ROOT"
}
trap cleanup EXIT INT TERM

fail() {
	echo "FAIL: $*" >&2
	for log in "$ROOT"/*.log "$RUNTIME"/DBSRV/run/Log/*.txt "$RUNTIME"/TMSRV/run/Log/*.txt; do
		[ -f "$log" ] || continue
		echo "--- $log ---" >&2
		tail -n 30 "$log" >&2 || true
	done
	exit 1
}

pass() { echo "ok - $*"; }

# --- unpack and install -----------------------------------------------------

mkdir -p "$ROOT/unpack" "$ROOT/units" "$ROOT/etc"
tar xzf "$ARCHIVE" -C "$ROOT/unpack" || fail "cannot unpack $ARCHIVE"

PAYLOAD="$(find "$ROOT/unpack" -maxdepth 1 -mindepth 1 -type d | head -n1)"
[ -n "$PAYLOAD" ] || fail "the archive has no top-level directory"

sh "$PAYLOAD/install.sh" --root "$RUNTIME" --user "$(id -un)" \
	--unit-dir "$ROOT/units" --env-dir "$ROOT/etc" > "$ROOT/install.log" 2>&1 ||
	fail "install.sh failed (see $ROOT/install.log)"
pass "install.sh populated the runtime root"

[ -x "$RUNTIME/DBSRV/run/dbsrv" ] || fail "dbsrv is missing from the runtime root"
[ -x "$RUNTIME/TMSRV/run/tmsrv" ] || fail "tmsrv is missing from the runtime root"
[ -x "$RUNTIME/bin/log-retention.sh" ] || fail "log-retention.sh is missing"

# The servers never create their log directories, so a missing ./Log would
# silently discard every log line. install.sh must provide them.
for server in DBSRV TMSRV; do
	for dir in Log DayLog chat_log item_log; do
		[ -d "$RUNTIME/$server/run/$dir" ] ||
			fail "$server/run/$dir is missing; the servers would drop every log line"
	done
done
pass "log directories exist for both servers"

for unit in dbsrv.service tmsrv@.service; do
	[ -f "$ROOT/units/$unit" ] || fail "unit $unit was not installed"
	grep -q "@W2PP_ROOT@" "$ROOT/units/$unit" && fail "unit $unit still has @W2PP_ROOT@"
	grep -q "$RUNTIME" "$ROOT/units/$unit" || fail "unit $unit does not point at the runtime root"
done
pass "units are rendered for the runtime root"

# --- version ----------------------------------------------------------------

version_line="$("$RUNTIME/DBSRV/run/dbsrv" --version)" || fail "dbsrv --version failed"
version_file="$(cat "$RUNTIME/share/w2pp-version.txt")"
server_version="${version_line#dbsrv }"
[ "$server_version" = "${version_file#w2pp }" ] ||
	fail "'$version_line' does not match '$version_file'"
pass "packaged version $server_version matches the binary and the version file"

# --- content and settings ---------------------------------------------------

bash "$SOURCE_DIR/tests/fixtures/content/prepare_legacy_source.sh" "$ROOT/legacy" > /dev/null ||
	fail "tests/fixtures/content/prepare_legacy_source.sh failed"

"$RUNTIME/bin/content-pack" migrate --source "$ROOT/legacy" \
	--output "$RUNTIME/Common/content" > "$ROOT/content-migrate.log" 2>&1 ||
	fail "content-pack migrate failed (see $ROOT/content-migrate.log)"

for server in DBSRV TMSRV; do
	printf 'config_version = 1\n\n[[server_list.groups]]\naddress = "127.0.0.1"\ngame_servers = ["127.0.0.1"]\n\n[dbsrv]\nhost = "%s"\nport = %s\ndatabase = "%s"\nuser = "%s"\nsslmode = "%s"\nadmin_ips = []\n\n[tmsrv]\nlocal_ip = "127.0.0.1"\n' \
		"$W2PP_PG_HOST" "${W2PP_PG_PORT:-5432}" "${W2PP_PG_DATABASE:-w2pp}" \
		"${W2PP_PG_USER:-w2pp}" "${W2PP_PG_SSLMODE:-prefer}" \
		> "$RUNTIME/$server/run/settings.toml"
done

"$RUNTIME/DBSRV/run/dbsrv" --check-settings > "$ROOT/dbsrv-check-settings.log" 2>&1 ||
	fail "dbsrv --check-settings failed"
"$RUNTIME/TMSRV/run/tmsrv" --check-settings > "$ROOT/tmsrv-check-settings.log" 2>&1 ||
	fail "tmsrv --check-settings failed"
"$RUNTIME/TMSRV/run/tmsrv" --check-content > "$ROOT/tmsrv-check-content.log" 2>&1 ||
	fail "tmsrv --check-content failed"
pass "installed payload passes both preflight check modes"

# --- database ---------------------------------------------------------------

# The password reaches DBSrv only through the environment file the unit reads.
umask 077
printf 'W2PP_PG_PASSWORD=%s\n' "${W2PP_PG_PASSWORD:-}" > "$ROOT/etc/dbsrv.env"
chmod 0600 "$ROOT/etc/dbsrv.env"

db_env() {
	set -a
	# shellcheck disable=SC1091
	. "$ROOT/etc/dbsrv.env"
	set +a
}

(cd "$RUNTIME/DBSRV/run" && db_env && "$RUNTIME/bin/dbimport" --empty) \
	> "$ROOT/dbimport.log" 2>&1 || fail "dbimport --empty failed (see $ROOT/dbimport.log)"
pass "database marked as an empty store through the environment file"

wait_for_port() {
	port="$1"
	timeout_s="$2"
	deadline=$((SECONDS + timeout_s))

	while [ "$SECONDS" -lt "$deadline" ]; do
		if (exec 9<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then
			exec 9>&-
			return 0
		fi
		sleep 0.1
	done

	return 1
}

wait_for_exit() {
	pid="$1"
	timeout_s="$2"
	deadline=$((SECONDS + timeout_s))

	while [ "$SECONDS" -lt "$deadline" ]; do
		if ! kill -0 "$pid" 2>/dev/null; then
			wait "$pid"
			return $?
		fi
		sleep 0.1
	done

	return 1
}

# --- servers ----------------------------------------------------------------

(cd "$RUNTIME/DBSRV/run" && db_env && exec "$RUNTIME/DBSRV/run/dbsrv") \
	> "$ROOT/dbsrv.log" 2>&1 &
DBSRV_PID=$!
wait_for_port 7514 20 || fail "DBSrv did not listen on 7514"
pass "DBSrv starts from the installed run directory with the environment file"

# First run: the console FIFO the runbook documents. A reload command must be
# applied while the service runs, and quit must exit cleanly.
CONSOLE_FIFO="$ROOT/tmsrv.fifo"
mkfifo "$CONSOLE_FIFO" || fail "mkfifo"

(cd "$RUNTIME/TMSRV/run" && W2PP_FORCE_CONSOLE=1 exec "$RUNTIME/TMSRV/run/tmsrv") \
	< "$CONSOLE_FIFO" > "$ROOT/tmsrv-console.log" 2>&1 &
TMSRV_PID=$!

# Open the write end before waiting for the listener: the child blocks opening
# the FIFO for reading until a writer appears.
exec 3> "$CONSOLE_FIFO"
wait_for_port 8281 20 || fail "TMSrv did not listen on 8281"
pass "TMSrv starts from the installed run directory"

# The documented port posture: the game port is public, the DB link and the
# retired admin port are bound but must not be exposed. Both servers use the
# loopback address from the generated settings here.
listeners="$(ss -lntH 2>/dev/null || true)"
for port in 8281 7514 8895; do
	printf '%s\n' "$listeners" | grep -q ":$port " ||
		fail "nothing listens on $port (expected the documented listener)"
done
pass "the documented listeners are bound: 8281, 7514, 8895"

# Each server must actually write a dated log file, which is the observable
# proof that the log directory exists and is writable under the unit sandbox.
for server in DBSRV TMSRV; do
	log_deadline=$((SECONDS + 10))
	until compgen -G "$RUNTIME/$server/run/Log/*.txt" > /dev/null; do
		[ "$SECONDS" -lt "$log_deadline" ] ||
			fail "$server wrote no Log/*.txt file"
		sleep 0.2
	done
done
pass "both servers write a dated log file into their run directory"

printf 'reloadmob\n' >&3

reload_deadline=$((SECONDS + 15))
while [ "$SECONDS" -lt "$reload_deadline" ]; do
	grep -q "npc generator reloaded" "$ROOT/tmsrv-console.log" 2>/dev/null && break
	sleep 0.2
done
grep -q "npc generator reloaded" "$ROOT/tmsrv-console.log" ||
	fail "the reloadmob command through the console FIFO was not applied"
pass "console FIFO applies reloadmob while the server runs"

printf 'quit\n' >&3
exec 3>&-
wait_for_exit "$TMSRV_PID" 30
quit_status=$?
TMSRV_PID=""
[ "$quit_status" -eq 0 ] || fail "TMSrv exited with status $quit_status after quit"
pass "TMSrv exits 0 after the console quit command"

# Second run: SIGTERM must take the same graceful path as quit, which is what
# systemd sends on `systemctl stop`.
(cd "$RUNTIME/TMSRV/run" && exec "$RUNTIME/TMSRV/run/tmsrv") > "$ROOT/tmsrv.log" 2>&1 &
TMSRV_PID=$!
wait_for_port 8281 20 || fail "TMSrv did not listen on 8281 for the SIGTERM run"

kill -TERM "$TMSRV_PID" 2>/dev/null || fail "cannot send SIGTERM to TMSrv"
wait_for_exit "$TMSRV_PID" 30
tmsrv_status=$?
TMSRV_PID=""
[ "$tmsrv_status" -eq 0 ] || fail "TMSrv exited with status $tmsrv_status after SIGTERM"
pass "TMSrv exits 0 on SIGTERM"

kill -TERM "$DBSRV_PID" 2>/dev/null || fail "cannot send SIGTERM to DBSrv"
wait_for_exit "$DBSRV_PID" 60
dbsrv_status=$?
DBSRV_PID=""
[ "$dbsrv_status" -eq 0 ] || fail "DBSrv exited with status $dbsrv_status after SIGTERM"
pass "DBSrv exits 0 on SIGTERM"

# --- log retention ----------------------------------------------------------

logs="$RUNTIME/DBSRV/run/Log"
mkdir -p "$logs" "$RUNTIME/TMSRV/run/chat_log"
touch -d "3 hours ago" "$logs/DB_today.txt"
touch -d "3 days ago" "$logs/DB_closed.txt"
touch -d "40 days ago" "$logs/DB_ancient.txt"

W2PP_LOG_RETENTION_DAYS=30 sh "$RUNTIME/bin/log-retention.sh" "$RUNTIME" ||
	fail "log-retention.sh failed"

[ -f "$logs/DB_today.txt" ] || fail "retention removed the active log file"
[ -f "$logs/DB_closed.txt.gz" ] || fail "retention did not compress a closed log file"
[ -e "$logs/DB_ancient.txt" ] && fail "retention kept a file past the window"
[ -e "$logs/DB_ancient.txt.gz" ] && fail "retention kept a compressed file past the window"
pass "log retention keeps the active file, compresses and prunes"

echo "all release payload checks passed"
