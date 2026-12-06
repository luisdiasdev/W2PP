#!/bin/sh
# Bounds the log files the servers write inside their run directories.
#
# The servers create one dated file per day under Log/, DayLog/, chat_log/ and
# item_log/ and keep the handle open until the next date change, so logrotate's
# copytruncate would zero out history and a glob-based rename would rotate files
# that are already closed. This script instead compresses closed files and
# deletes anything older than the retention window, leaving the active file
# untouched.
#
# usage: log-retention.sh [runtime root]
#        W2PP_LOG_RETENTION_DAYS overrides the 14 day default.

set -eu

root="${1:-/opt/w2pp}"
days="${W2PP_LOG_RETENTION_DAYS:-14}"

case "$days" in
	'' | *[!0-9]*)
		echo "log-retention: W2PP_LOG_RETENTION_DAYS must be a number, got '$days'" >&2
		exit 2
		;;
esac

[ -d "$root" ] || exit 0

for dir in \
	"DBSRV/run/Log" "DBSRV/run/DayLog" "DBSRV/run/chat_log" "DBSRV/run/item_log" \
	"TMSRV/run/Log" "TMSRV/run/DayLog" "TMSRV/run/chat_log" "TMSRV/run/item_log"
do
	path="$root/$dir"
	[ -d "$path" ] || continue

	# A file is closed once its date is in the past; compress only those so the
	# running process never writes into a compressed file.
	find "$path" -maxdepth 1 -type f -name '*.txt' -mtime +1 -exec gzip -q {} \;
	find "$path" -maxdepth 1 -type f \( -name '*.txt' -o -name '*.txt.gz' \) \
		-mtime +"$days" -delete
done
