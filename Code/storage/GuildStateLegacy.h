/*
 * Legacy guild-state reader used by dbimport --guild-state.
 *
 * The parser is deliberately free of database code so the file formats can be
 * validated in unit tests without a PostgreSQL server.
 */

#ifndef W2PP_STORAGE_GUILDSTATELEGACY_H
#define W2PP_STORAGE_GUILDSTATELEGACY_H

#include <string>
#include <vector>

namespace storage
{

struct LegacyGuildZone
{
	int charge_guild = 0;
	int challenge_guild = 0;
	int city_tax = 10;
	int clan = 0;
	int victory = 0;
	int challenge_money = 0;
};

struct LegacyGuildServer
{
	int group = 0;
	int server = 0;
	int guild_counter = 1;
	bool has_guild_file = false;
	bool has_challenge_file = false;
	LegacyGuildZone zones[5];
};

struct LegacyGuildInfoRow
{
	int group = 0;
	int guild = 0;
	int fame = 0;
	int clan = 0;
	int citizen = 0;
};

struct LegacyGuildTransferRow
{
	int group = 0;
	int sequence = 0;
	int source_conn = 0;
	int source_guild = 0;
};

struct LegacyGuildTree
{
	std::vector<LegacyGuildServer> servers;
	std::vector<LegacyGuildInfoRow> info;
	std::vector<LegacyGuildTransferRow> transfers;
	std::vector<int> groups;

	bool has_guild_info_file = false;
	bool has_transfer_file = false;

	int mapped = 0;
	int defaulted = 0;
	int rejected = 0;
	bool success = false;

	std::vector<std::string> lines;
};

/*
 * Read Guild_<g>_<s>.txt, Chall_<g>_<s>.txt, GuildInfo and Trans.txt from
 * `directory`. Malformed or out-of-range records are rejected and make the
 * result unsuccessful; missing optional files are reported as defaulted.
 */
bool LoadLegacyGuildTree(const std::string &directory, LegacyGuildTree *out,
	std::string *error);

} // namespace storage

#endif
