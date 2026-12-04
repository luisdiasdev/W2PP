/*
 * Verified map sidecar application.
 *
 * The loader stores the raw heightmap and attribute-map bytes on the snapshot.
 * This helper copies them into caller-provided grids without depending on
 * Basedef.h, so the size checks stay testable without the legacy ABI.
 */

#ifndef W2PP_CONTENT_MAPDATA_H
#define W2PP_CONTENT_MAPDATA_H

#include "Types.h"

#include <cstddef>
#include <string>

namespace content
{

// Copies both map grids. Fails when either sidecar has an unexpected size or a
// destination buffer is too small.
bool ApplyMapData(const MapData &maps, void *heightmap,
	std::size_t heightmapSize, void *attributeMap,
	std::size_t attributeMapSize, std::string *error);

} // namespace content

#endif
