#!/usr/bin/env bash
# Builds a throwaway `content-pack migrate` source from the legacy fixture.
#
# The legacy fixture in this directory does not keep the 16 MiB heightmap and
# 1 MiB attribute map sidecars, but the game-server content requires the maps
# pack. Generating the sidecars per run keeps the repository small while still
# exercising the real migration path.
#
# Usage: prepare_legacy_source.sh <destination>

set -eu

if [ $# -ne 1 ]; then
	echo "usage: $0 <destination>" >&2
	exit 2
fi

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LEGACY="$HERE/legacy"
DESTINATION="$1"

if [ ! -d "$LEGACY" ]; then
	echo "legacy content fixture not found: $LEGACY" >&2
	exit 2
fi

rm -rf "$DESTINATION"
mkdir -p "$DESTINATION"
cp -R "$LEGACY/." "$DESTINATION/"

# 4096 x 4096 height grid and 1024 x 1024 attribute grid, zeroed. The sizes are
# the ones Code/content/Types.h validates (kHeightmapBytes, kAttributeMapBytes).
head -c $((4096 * 4096)) /dev/zero > "$DESTINATION/heightmap.dat"
head -c $((1024 * 1024)) /dev/zero > "$DESTINATION/AttributeMap.dat"

printf '%s\n' "$DESTINATION"
