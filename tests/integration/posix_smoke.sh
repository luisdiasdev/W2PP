#!/usr/bin/env bash
# POSIX smoke test for the DBSrv/TMSrv host.
#
# 1. Builds a temporary runtime tree (no repository-relative data required).
# 2. Starts DBSrv and waits for its game port.
# 3. Starts TMSrv with W2PP_FORCE_CONSOLE=1, connects to the 8281 listener,
#    sends the init handshake, then sends "quit" through the console pipe.
# 4. Repeats the run and shuts TMSrv down with SIGINT, then with SIGTERM, so
#    both termination paths are proven to use the same graceful handler as
#    "quit".
#
# Every wait is timeout-bounded and the temporary tree is removed on exit.

set -u

EXE_DIR=""
SOURCE_DIR=""
ROOT=""

while [ $# -gt 0 ]; do
	case "$1" in
		--exe-dir) EXE_DIR="$2"; shift 2 ;;
		--source-dir) SOURCE_DIR="$2"; shift 2 ;;
		--root) ROOT="$2"; shift 2 ;;
		*) echo "unknown argument: $1" >&2; exit 2 ;;
	esac
done

if [ -z "$EXE_DIR" ] || [ -z "$SOURCE_DIR" ]; then
	echo "usage: $0 --exe-dir <dir> --source-dir <repo> [--root <dir>]" >&2
	exit 2
fi

# The script changes directory into the runtime root, so make every input path
# absolute before that happens.
EXE_DIR="$(CDPATH='' cd -- "$EXE_DIR" && pwd)" || {
	echo "invalid --exe-dir: $EXE_DIR" >&2
	exit 2
}
SOURCE_DIR="$(CDPATH='' cd -- "$SOURCE_DIR" && pwd)" || {
	echo "invalid --source-dir: $SOURCE_DIR" >&2
	exit 2
}

if [ -n "$ROOT" ]; then
	mkdir -p "$ROOT" || exit 2
	ROOT="$(CDPATH='' cd -- "$ROOT" && pwd)" || exit 2
fi

for required in dbsrv dbimport tmsrv content-pack; do
	if [ ! -x "$EXE_DIR/$required" ]; then
		echo "missing executable: $EXE_DIR/$required" >&2
		exit 2
	fi
done

# DBSrv now needs PostgreSQL and a completed import. CTest skips this test when
# no database is provisioned; run it through tests/db/run_db_tests.sh locally to
# export the W2PP_PG_* variables.
if [ -z "${W2PP_PG_HOST:-}" ]; then
	echo "skip: PostgreSQL is not configured (run through tests/db/run_db_tests.sh)" >&2
	exit 77
fi

if [ -z "$ROOT" ]; then
	ROOT="$(mktemp -d "${TMPDIR:-/tmp}/w2pp-smoke.XXXXXX")" || exit 2
fi
BIN_DIR="$ROOT/bin"
DATA_DIR="$ROOT/data"
LOG_DIR="$ROOT/logs"
CONSOLE_FIFO="$ROOT/console"
DBSRV_PID=""
TMSRV_PID=""
CONSOLE_FD=""

cleanup() {
	trap - EXIT INT TERM
	if [ -n "$CONSOLE_FD" ]; then
		eval "exec $CONSOLE_FD>&-" 2>/dev/null || true
	fi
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
	if [ -f "$ROOT/dbimport.log" ]; then
		echo "--- dbimport.log ---" >&2
		tail -n 40 "$ROOT/dbimport.log" >&2 || true
	fi
	if [ -f "$ROOT/dbsrv.log" ]; then
		echo "--- dbsrv.log ---" >&2
		tail -n 40 "$ROOT/dbsrv.log" >&2 || true
	fi
	if [ -f "$ROOT/tmsrv.log" ]; then
		echo "--- tmsrv.log ---" >&2
		tail -n 40 "$ROOT/tmsrv.log" >&2 || true
	fi
	exit 1
}

pass() {
	echo "ok - $*"
}

mkdir -p "$BIN_DIR" "$DATA_DIR" "$LOG_DIR"

cp "$EXE_DIR/dbsrv" "$EXE_DIR/tmsrv" "$BIN_DIR/"

printf 'config_version = 1\n\n[[server_list.groups]]\naddress = "127.0.0.1"\ngame_servers = ["127.0.0.1"]\n\n[dbsrv]\nhost = "%s"\nport = %s\ndatabase = "%s"\nuser = "%s"\nsslmode = "%s"\nadmin_ips = ["127.0.0.1"]\n\n[tmsrv]\nlocal_ip = "127.0.0.1"\n' \
	"$W2PP_PG_HOST" "${W2PP_PG_PORT:-5432}" "${W2PP_PG_DATABASE:-w2pp}" \
	"${W2PP_PG_USER:-w2pp}" "${W2PP_PG_SSLMODE:-prefer}" > "$ROOT/settings.toml"

# Generate the content pack before any content check: the servers load the
# migrated packs from <root>/data and do not fall back to the legacy files. The
# helper adds the 16 MiB heightmap and 1 MiB attribute map the repository does
# not keep, because the game server requires the maps pack.
MIGRATE_SOURCE="$ROOT/migrate-source"
bash "$SOURCE_DIR/tests/fixtures/content/prepare_legacy_source.sh" "$MIGRATE_SOURCE" > /dev/null ||
	fail "tests/fixtures/content/prepare_legacy_source.sh failed"
"$EXE_DIR/content-pack" migrate \
	--source "$MIGRATE_SOURCE" \
	--output "$DATA_DIR" > "$ROOT/content-migrate.log" 2>&1 ||
	fail "content-pack migrate failed (see $ROOT/content-migrate.log)"

"$EXE_DIR/content-pack" build --client \
	--content "$DATA_DIR" \
	--output "$DATA_DIR/client" > "$ROOT/content-build.log" 2>&1 ||
	fail "content-pack build --client failed (see $ROOT/content-build.log)"

# The copies run from <root>/bin, so they resolve <root> from their own
# location and read the settings.toml written above.
"$BIN_DIR/dbsrv" --root "$ROOT" --check-settings > "$ROOT/dbsrv-check.log" 2>&1 ||
	fail "dbsrv --check-settings failed (see $ROOT/dbsrv-check.log)"
"$BIN_DIR/tmsrv" --root "$ROOT" --check-settings > "$ROOT/tmsrv-check.log" 2>&1 ||
	fail "tmsrv --check-settings failed (see $ROOT/tmsrv-check.log)"
"$BIN_DIR/tmsrv" --root "$ROOT" --check-content > "$ROOT/tmsrv-content-check.log" 2>&1 ||
	fail "tmsrv --check-content failed (see $ROOT/tmsrv-content-check.log)"

wait_for_port() {
	local port="$1"
	local timeout_s="$2"
	local deadline=$((SECONDS + timeout_s))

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
	local pid="$1"
	local timeout_s="$2"
	local deadline=$((SECONDS + timeout_s))

	while [ "$SECONDS" -lt "$deadline" ]; do
		if ! kill -0 "$pid" 2>/dev/null; then
			wait "$pid"
			return $?
		fi
		sleep 0.1
	done

	return 1
}

send_init_handshake() {
	# Scope the redirection to the group: a bare `exec ... 2>/dev/null` would
	# silence the script's own stderr (and its FAIL diagnostics) permanently.
	{ exec 9<>"/dev/tcp/127.0.0.1/8281"; } 2>/dev/null || return 1
	printf '\x11\xf3\x11\x1f' >&9 || { exec 9>&-; return 1; }
	# A successful open already proves the listener accepted; keep the socket
	# briefly so the server observes the init bytes.
	sleep 0.3
	exec 9>&-
	return 0
}

send_oversized_frame() {
	{ exec 8<>"/dev/tcp/127.0.0.1/8281"; } 2>/dev/null || return 1
	# Init handshake followed by a header declaring a 0xFFFF-byte frame, which
	# is outside the supported size window.
	printf '\x11\xf3\x11\x1f\xff\xff\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00' >&8 ||
		{ exec 8>&-; return 1; }
	sleep 0.3
	exec 8>&-
	return 0
}

# --- DBSrv -----------------------------------------------------------------

# Mark the throwaway database as an intentionally empty store so DBSrv's
# import_state check passes. The credentials come from the environment.
(cd "$ROOT" && "$EXE_DIR/dbimport" --root "$ROOT" --empty) > "$ROOT/dbimport.log" 2>&1 ||
	fail "dbimport --empty failed (see $ROOT/dbimport.log)"

"$BIN_DIR/dbsrv" --root "$ROOT" > "$ROOT/dbsrv.log" 2>&1 &
DBSRV_PID=$!

wait_for_port 7514 15 || fail "DBSrv did not listen on 7514 (pid $DBSRV_PID)"

if ! kill -0 "$DBSRV_PID" 2>/dev/null; then
	fail "DBSrv exited during startup"
fi

pass "DBSrv listens on 7514"

# --- TMSrv: console quit ---------------------------------------------------

mkfifo "$CONSOLE_FIFO" || fail "mkfifo"

# Open the FIFO for reading in the child first (it blocks there), then open the
# single write end in the parent. Opening read-write in the parent would leave a
# writer behind and the console thread would never see EOF after "quit".
W2PP_FORCE_CONSOLE=1 "$BIN_DIR/tmsrv" --root "$ROOT" <"$CONSOLE_FIFO" > "$ROOT/tmsrv.log" 2>&1 &
TMSRV_PID=$!

exec 3>"$CONSOLE_FIFO"
CONSOLE_FD=3

wait_for_port 8281 20 || fail "TMSrv did not listen on 8281 (pid $TMSRV_PID)"
send_init_handshake || fail "init handshake on 8281 failed"
pass "TMSrv accepts the init handshake on 8281"

send_oversized_frame || fail "could not send the oversized frame probe"
sleep 0.3
grep -q "frame size out of range" "$ROOT/tmsrv.log" ||
	fail "oversized frame was not rejected with a logged close"
pass "TMSrv rejects an oversized frame with a logged close"

printf 'quit\n' >&3
exec 3>&-
CONSOLE_FD=""

wait_for_exit "$TMSRV_PID" 20
TMSRV_STATUS=$?

if kill -0 "$TMSRV_PID" 2>/dev/null; then
	kill -TERM "$TMSRV_PID" 2>/dev/null || true
	fail "TMSrv did not exit after quit"
fi

TMSRV_PID=""

[ "$TMSRV_STATUS" -eq 0 ] || fail "TMSrv quit exit status $TMSRV_STATUS"
pass "TMSrv exits cleanly after quit"

# --- TMSrv: SIGINT and SIGTERM --------------------------------------------

# Both signals must take the same graceful path as "quit": the listener
# stops, the accepted session is closed (and logged) through the shutdown
# handler, and the process exits with success.

check_signal_shutdown() {
	local signal="$1"
	local log="$2"

	# Force-console mirrors the log to stdout (a non-TTY run keeps it only in
	# Log/), so the assertions below can read the same trace on every host.
	W2PP_FORCE_CONSOLE=1 "$BIN_DIR/tmsrv" --root "$ROOT" > "$log" 2>&1 < /dev/null &
	TMSRV_PID=$!

	wait_for_port 8281 20 || fail "the SIG$signal probe did not listen on 8281"
	send_init_handshake || fail "the SIG$signal probe init handshake on 8281 failed"

	kill "-$signal" "$TMSRV_PID" || fail "failed to send SIG$signal"

	wait_for_exit "$TMSRV_PID" 20
	local status=$?

	if kill -0 "$TMSRV_PID" 2>/dev/null; then
		kill -TERM "$TMSRV_PID" 2>/dev/null || true
		fail "TMSrv did not exit after SIG$signal"
	fi

	TMSRV_PID=""

	[ "$status" -eq 0 ] || fail "TMSrv SIG$signal exit status $status"

	# A killed process would leave a non-zero status; the shared signal handler
	# also has to have completed the normal startup/accept path before it ran.
	grep -q "game server starting" "$log" ||
		fail "SIG$signal log is missing the startup banner"
	grep -q "sys,accept" "$log" ||
		fail "SIG$signal log is missing the accepted session"
	pass "TMSrv exits cleanly on SIG$signal through the graceful handler"
}

check_signal_shutdown INT "$ROOT/tmsrv-sigint.log"
check_signal_shutdown TERM "$ROOT/tmsrv-sigterm.log"

exit 0
