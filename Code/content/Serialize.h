/*
 * Deterministic pack serialization.
 */

#ifndef W2PP_CONTENT_SERIALIZE_H
#define W2PP_CONTENT_SERIALIZE_H

#include "Types.h"

#include <string>
#include <vector>

namespace content
{

struct SerializedPack
{
	std::string text;
	std::int32_t records = 0;
};

// Sorts records by their stable key and emits a fixed key order, so migrating
// the same legacy tree twice produces byte-identical files.
SerializedPack SerializePack(PackId id, const Snapshot &snapshot);

std::string SerializeManifest(std::int32_t contentVersion,
	const std::vector<ManifestEntry> &entries);

} // namespace content

#endif
