/*
 * One-time guild-state importer for dbimport --guild-state.
 */

#ifndef W2PP_STORAGE_GUILDSTATEIMPORTER_H
#define W2PP_STORAGE_GUILDSTATEIMPORTER_H

#include <string>

#include "GuildRepository.h"
#include "LegacyImporter.h"

namespace storage
{

class GuildStateImporter
{
public:
	explicit GuildStateImporter(GuildRepository &repository);

	ImportReport Run(const ImportOptions &options, std::string *error);

private:
	GuildRepository &repository_;
};

} // namespace storage

#endif
