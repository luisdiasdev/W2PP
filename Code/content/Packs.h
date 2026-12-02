/*
 * Typed pack table parsing and validation.
 */

#ifndef W2PP_CONTENT_PACKS_H
#define W2PP_CONTENT_PACKS_H

#include "Types.h"

#include <string>

namespace content
{

// Parses one typed pack and stores it on `snapshot`. The existing fields of
// other packs are left untouched.
bool ParsePackText(PackId id, const std::string &text,
	const std::string &file, Snapshot *snapshot, Diagnostic *diagnostic);

// Number of records the manifest must declare for the parsed pack.
std::int32_t RecordCount(PackId id, const Snapshot &snapshot);

// Cross-pack checks: item effects must exist in the effects pack and the
// initial, level and castle item references must exist in the item pack. Spawn
// leader/follower names must exist in the mobs pack.
bool ValidateReferences(const Snapshot &snapshot, Diagnostic *diagnostic);

const MobEntry *FindMob(const Snapshot &snapshot, const std::string &ns,
	const std::string &name);
const SummonEntry *FindSummon(const Snapshot &snapshot, std::int32_t slot);
const BaseMobEntry *FindBaseMob(const Snapshot &snapshot, std::int32_t cls);
const SpawnEntry *FindSpawn(const Snapshot &snapshot, std::int32_t index);

} // namespace content

#endif
