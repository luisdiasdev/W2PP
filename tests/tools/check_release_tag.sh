#!/bin/sh
# Fails when a release tag does not match the version the build reports.
#
# The archive name, the packaged version file and every binary take their
# version from the same project version; the tag is the remaining input, so it
# is checked here before anything is published.
#
# A pre-release suffix is allowed: `v1.2.3-rc1` compares against project version
# 1.2.3 and is published as a GitHub pre-release.
#
# usage: check_release_tag.sh <tag> <generated Version.h>

set -eu

if [ $# -ne 2 ]; then
	echo "usage: check_release_tag.sh <tag> <generated Version.h>" >&2
	exit 2
fi

tag=$1
header=$2

if [ ! -f "$header" ]; then
	echo "$header: not found" >&2
	exit 2
fi

version=$(sed -n 's/.*#define W2PP_VERSION "\(.*\)"/\1/p' "$header")

if [ -z "$version" ]; then
	echo "$header: no W2PP_VERSION" >&2
	exit 2
fi

base=${tag#v}
case "$base" in
	*-*) base_version=${base%%-*} ;;
	*) base_version=$base ;;
esac

if [ "$base_version" != "$version" ]; then
	echo "tag $tag does not match the project version $version" >&2
	echo "bump project(VERSION ...) in CMakeLists.txt or retag; nothing was published" >&2
	exit 1
fi

echo "tag $tag matches the project version $version"
