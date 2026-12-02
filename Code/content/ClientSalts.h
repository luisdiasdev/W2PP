/*
 * client.toml: the salts the legacy binaries embed after their tables.
 *
 * The migration captures them from an existing ItemList.bin/SkillData.bin so
 * a rebuilt artifact keeps the same trailing value. When the legacy files are
 * absent the fixed default zero is used and the caller warns.
 */

#ifndef W2PP_CONTENT_CLIENTSALTS_H
#define W2PP_CONTENT_CLIENTSALTS_H

#include "Types.h"

#include <string>

namespace content
{

constexpr std::int32_t kDefaultClientSalt = 0;

// Reads the trailing four bytes of the legacy binaries below `sourceRoot`.
ClientSalts CaptureClientSalts(const std::string &sourceRoot);

// Reads client.toml from `packRoot`. A missing file yields the defaults.
bool LoadClientSalts(const std::string &packRoot, ClientSalts *salts,
	std::string *error);

// Writes client.toml below `packRoot`, refusing to replace operator edits.
bool WriteClientSalts(const std::string &packRoot, const ClientSalts &salts,
	bool overwrite, std::string *error);

} // namespace content

#endif
