#!/bin/sh
# Fails when a packaged Linux x86_64 binary would need a library the documented
# host does not provide.
#
# The vcpkg x64-linux triplet links libpq and OpenSSL statically, so a server
# must need only the C++ runtime, libm, libgcc and libc. A new shared dependency
# or a leftover build-tree RPATH would produce an archive that cannot start on a
# clean host, so both are rejected here instead of at the operator.
#
# usage: check_release_dependencies.sh <binary>...

set -eu

if [ $# -lt 1 ]; then
	echo "usage: check_release_dependencies.sh <binary>..." >&2
	exit 2
fi

allowed='^(libstdc\+\+\.so\.6|libm\.so\.6|libgcc_s\.so\.1|libc\.so\.6)$'
status=0

for binary in "$@"; do
	if [ ! -f "$binary" ]; then
		echo "$binary: not found" >&2
		exit 2
	fi

	needed=$(readelf -d "$binary" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p')
	unexpected=$(printf '%s\n' "$needed" | grep -Ev "$allowed" || true)

	if [ -n "$unexpected" ]; then
		echo "$binary: unexpected shared libraries:" >&2
		printf '  %s\n' $unexpected >&2
		status=1
	fi

	if readelf -d "$binary" | grep -Eq 'RPATH|RUNPATH'; then
		echo "$binary: carries an RPATH/RUNPATH" >&2
		status=1
	fi
done

if [ "$status" -ne 0 ]; then
	echo "the release payload must run against system libraries only" >&2
fi

exit "$status"
