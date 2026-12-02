/*
 * Client artifact generation.
 *
 * The legacy server wrote ItemList.bin/SkillData.bin and their checksum
 * headers while loading the CSV tables. The build now owns that step: the
 * helpers below take an explicit output path and salt so the output is
 * reproducible and needs no random state.
 */

#ifndef W2PP_CONTENT_CLIENTARTIFACTS_H
#define W2PP_CONTENT_CLIENTARTIFACTS_H

#include "Types.h"

#include <string>

struct STRUCT_ITEMLIST;
struct STRUCT_SPELL;

namespace content
{

// Writes one obfuscated item table, its four-byte salt and ItemCSum.h.
bool WriteItemArtifact(const STRUCT_ITEMLIST *items, const std::string &dataPath,
	const std::string &headerPath, std::int32_t salt, std::string *error);

// Writes one obfuscated skill table, its four-byte salt and SkillCSum.h.
bool WriteSkillArtifact(const STRUCT_SPELL *skills, const std::string &dataPath,
	const std::string &headerPath, std::int32_t salt, std::string *error);

// Applies the pack tables to local copies of the legacy structures and writes
// ItemList.bin, SkillData.bin, ItemCSum.h and SkillCSum.h below `outputDir`.
bool WriteClientArtifacts(const Snapshot &snapshot, const ClientSalts &salts,
	const std::string &outputDir, std::string *error);

} // namespace content

#endif
