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
// initial, level and castle item references must exist in the item pack.
bool ValidateReferences(const Snapshot &snapshot, Diagnostic *diagnostic);

} // namespace content

#endif
