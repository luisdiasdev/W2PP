#include "MapData.h"

#include <cstring>

namespace content
{

bool ApplyMapData(const MapData &maps, void *heightmap,
	std::size_t heightmapSize, void *attributeMap,
	std::size_t attributeMapSize, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (heightmap == nullptr
		|| maps.heightmap.bytes.size()
			!= static_cast<std::size_t>(kHeightmapBytes))
	{
		if (error != nullptr)
			*error = "heightmap sidecar has "
				+ std::to_string(maps.heightmap.bytes.size())
				+ " bytes; expected " + std::to_string(kHeightmapBytes);

		return false;
	}

	if (attributeMap == nullptr
		|| maps.attribute_map.bytes.size()
			!= static_cast<std::size_t>(kAttributeMapBytes))
	{
		if (error != nullptr)
			*error = "attribute-map sidecar has "
				+ std::to_string(maps.attribute_map.bytes.size())
				+ " bytes; expected " + std::to_string(kAttributeMapBytes);

		return false;
	}

	if (heightmapSize < static_cast<std::size_t>(kHeightmapBytes))
	{
		if (error != nullptr)
			*error = "heightmap destination holds "
				+ std::to_string(heightmapSize) + " bytes; expected "
				+ std::to_string(kHeightmapBytes);

		return false;
	}

	if (attributeMapSize < static_cast<std::size_t>(kAttributeMapBytes))
	{
		if (error != nullptr)
			*error = "attribute-map destination holds "
				+ std::to_string(attributeMapSize) + " bytes; expected "
				+ std::to_string(kAttributeMapBytes);

		return false;
	}

	std::memcpy(heightmap, maps.heightmap.bytes.data(),
		static_cast<std::size_t>(kHeightmapBytes));
	std::memcpy(attributeMap, maps.attribute_map.bytes.data(),
		static_cast<std::size_t>(kAttributeMapBytes));
	return true;
}

} // namespace content
