/*
 * Applies a validated content snapshot to the legacy globals.
 *
 * This translation unit is part of w2pp_core because it touches Basedef.h and
 * the legacy ABI layout. The parser and pack model stay in w2pp_content.
 */

#ifndef W2PP_CONTENT_LEGACYAPPLY_H
#define W2PP_CONTENT_LEGACYAPPLY_H

#include "content/Types.h"

#include <string>

struct STRUCT_MOB;
struct STRUCT_MERC;

namespace content
{

// Copies effects, rates, guild names and initial items into the legacy globals.
bool ApplyShared(const Snapshot &snapshot, std::string *error);

// Rebuilds the server-side guild name table, then the client table for the
// currently selected group when one has been selected.
bool ApplyGuilds(const Snapshot &snapshot, std::string *error);

// Rebuilds the client-facing guild name table for one group.
bool ApplyClientGuilds(const Snapshot &snapshot, int group, std::string *error);

// Copies a validated mob record into a legacy STRUCT_MOB, zeroing the
// destination first so padding and untouched slots stay deterministic.
void ApplyMobSpec(const MobSpec &spec, STRUCT_MOB *mob);

// Copies a validated merchant into a legacy STRUCT_MERC, zeroing the
// destination and marking it active. Stock is reset from the pack.
void ApplyMerchantSpec(const MerchantEntry &entry, STRUCT_MERC *merc);

} // namespace content

#endif
