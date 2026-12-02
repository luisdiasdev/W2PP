/*
 * Guild world-state repository for DBSrv.
 *
 * TMSrv never links this class; DBSrv is the only process that talks to the
 * guild tables. Counters, zones and challenge bids are scoped per
 * (group, server); info and relations are scoped per group and guild id;
 * names add the game-server index; transfers are group-wide sequences.
 */

#ifndef W2PP_STORAGE_GUILDREPOSITORY_H
#define W2PP_STORAGE_GUILDREPOSITORY_H

#include <string>
#include <vector>

#include "Database.h"
#include "Records.h"

namespace storage
{

enum class GuildStateSaveResult
{
	Saved,
	Stale,
	Error
};

class GuildRepository
{
public:
	GuildRepository(Database &database);

	// Load every guild row for a group. Missing tables/rows are not an error.
	bool LoadGroup(int group, GuildGroupState *out, std::string *error);

	// Return the stored (group, server) state, inserting the legacy defaults
	// (counter 1, five zones with tax 10, zero ownership/bids) when absent.
	bool EnsureServer(int group, int server, GuildStateRecord *state,
		GuildZoneRecord zones[5], std::string *error);

	/*
	 * Persist a complete state update in one transaction. Updates older than
	 * or equal to the stored revision are ignored and reported as Stale;
	 * stored_revision receives the value left in the database.
	 */
	GuildStateSaveResult SaveState(const GuildStateRecord &state,
		const GuildZoneRecord zones[5], long long *stored_revision,
		std::string *error);

	bool SaveInfo(const GuildInfoRecord &record, std::string *error);
	bool SaveRelation(const GuildRelationRecord &record, std::string *error);
	bool SaveName(const GuildNameRecord &record, std::string *error);
	bool SaveTransfer(const GuildTransferRecord &record, std::string *error);

	bool LoadTransfers(int group, std::vector<GuildTransferRecord> *out,
		std::string *error);

	// True when any guild table already contains a row for the group.
	bool AnyRows(int group, bool *any, std::string *error);

	// Import support: replace every guild row for the group in one transaction.
	bool ReplaceGroup(int group, const GuildGroupState &rows,
		std::string *error);

private:
	Database &database_;
};

} // namespace storage

#endif
