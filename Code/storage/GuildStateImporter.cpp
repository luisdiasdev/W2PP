#include "GuildStateImporter.h"

#include "GuildStateLegacy.h"

#include <fstream>
#include <string>
#include <vector>

namespace storage
{

GuildStateImporter::GuildStateImporter(GuildRepository &repository)
	: repository_(repository)
{
}

ImportReport GuildStateImporter::Run(const ImportOptions &options,
	std::string *error)
{
	ImportReport report;

	LegacyGuildTree tree;
	std::string parseError;

	if (!LoadLegacyGuildTree(options.guild_state, &tree, &parseError))
	{
		if (error != nullptr)
			*error = parseError;
		report.success = false;
		return report;
	}

	report.lines.insert(report.lines.end(), tree.lines.begin(), tree.lines.end());
	report.rejected += tree.rejected;
	report.guild_records += tree.mapped;

	if (tree.rejected > 0)
	{
		report.success = false;
		report.lines.push_back(report.Summary());

		if (!options.report_path.empty())
		{
			std::ofstream stream(options.report_path, std::ios::trunc);

			for (const std::string &line : report.lines)
				stream << line << '\n';
		}

		return report;
	}

	for (int group : tree.groups)
	{
		bool any = false;
		std::string lookupError;

		if (!repository_.AnyRows(group, &any, &lookupError))
		{
			report.lines.push_back("rejected group " + std::to_string(group)
				+ ": " + lookupError);
			++report.rejected;
			continue;
		}

		if (any && !options.replace)
		{
			report.lines.push_back("rejected group " + std::to_string(group)
				+ ": guild rows already exist (use --replace)");
			++report.rejected;
			continue;
		}

		GuildGroupState rows;

		for (const LegacyGuildServer &server : tree.servers)
		{
			if (server.group != group)
				continue;

			GuildStateRecord state;
			state.group_id = group;
			state.server_id = server.server;
			state.guild_counter = server.guild_counter;
			state.revision = 0;
			rows.states.push_back(state);

			for (int zone = 0; zone < 5; ++zone)
			{
				GuildZoneRecord row;
				row.group_id = group;
				row.server_id = server.server;
				row.zone_id = zone;
				row.charge_guild = server.zones[zone].charge_guild;
				row.challenge_guild = server.zones[zone].challenge_guild;
				row.city_tax = server.zones[zone].city_tax;
				row.clan = server.zones[zone].clan;
				row.victory = server.zones[zone].victory;
				row.challenge_money = server.zones[zone].challenge_money;
				rows.zones.push_back(row);
			}
		}

		for (const LegacyGuildInfoRow &info : tree.info)
		{
			if (info.group != group)
				continue;

			GuildInfoRecord row;
			row.group_id = group;
			row.guild_id = info.guild;
			row.fame = info.fame;
			row.clan = info.clan;
			row.citizen = info.citizen;
			rows.info.push_back(row);
		}

		for (const LegacyGuildTransferRow &transfer : tree.transfers)
		{
			if (transfer.group != group)
				continue;

			GuildTransferRecord row;
			row.group_id = group;
			row.sequence = transfer.sequence;
			row.source_conn = transfer.source_conn;
			row.source_guild = transfer.source_guild;
			rows.transfers.push_back(row);
		}

		if (options.dry_run)
		{
			report.lines.push_back("dry-run group " + std::to_string(group)
				+ ": validated, not written");
			continue;
		}

		std::string writeError;

		if (!repository_.ReplaceGroup(group, rows, &writeError))
		{
			report.lines.push_back("rejected group " + std::to_string(group)
				+ ": " + writeError);
			++report.rejected;
			continue;
		}

		report.lines.push_back("imported group " + std::to_string(group)
			+ ": " + std::to_string(rows.states.size()) + " servers, "
			+ std::to_string(rows.zones.size()) + " zones, "
			+ std::to_string(rows.info.size()) + " guild info, "
			+ std::to_string(rows.transfers.size()) + " transfers");
	}

	report.success = report.rejected == 0 && tree.success;
	report.lines.push_back(report.Summary());

	if (!options.report_path.empty())
	{
		std::ofstream stream(options.report_path, std::ios::trunc);

		for (const std::string &line : report.lines)
			stream << line << '\n';
	}

	return report;
}

} // namespace storage
