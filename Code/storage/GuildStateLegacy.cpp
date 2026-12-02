#include "GuildStateLegacy.h"

#include "../Basedef.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace storage
{
namespace
{

namespace fs = std::filesystem;

std::vector<unsigned char> ReadAll(const fs::path &path)
{
	std::ifstream stream(path, std::ios::binary);
	return std::vector<unsigned char>(
		std::istreambuf_iterator<char>(stream),
		std::istreambuf_iterator<char>());
}

std::vector<std::string> ListFiles(const fs::path &root, std::string *error)
{
	std::vector<std::string> files;
	std::error_code code;

	if (!fs::is_directory(root, code))
		return files;

	for (const auto &entry : fs::recursive_directory_iterator(root, code))
	{
		if (code)
			break;
		if (!entry.is_regular_file())
			continue;
		files.push_back(entry.path().string());
	}

	if (code && error != nullptr)
		*error = "cannot walk " + root.string() + ": " + code.message();

	std::sort(files.begin(), files.end());
	return files;
}

bool ParseInts(const std::vector<unsigned char> &bytes, std::vector<int> *out,
	std::string *error)
{
	out->clear();

	const std::string text(bytes.begin(), bytes.end());
	std::size_t position = 0;

	// Legacy Windows text files may start with a UTF-8 BOM.
	if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF
		&& static_cast<unsigned char>(text[1]) == 0xBB
		&& static_cast<unsigned char>(text[2]) == 0xBF)
		position = 3;

	while (position < text.size())
	{
		while (position < text.size()
			&& std::isspace(static_cast<unsigned char>(text[position])))
			++position;

		if (position >= text.size())
			break;

		std::size_t start = position;
		const char *begin = text.c_str() + position;
		char *end = nullptr;

		errno = 0;
		long value = std::strtol(begin, &end, 10);

		if (end == begin || errno == ERANGE)
		{
			if (error != nullptr)
				*error = "invalid integer at byte " + std::to_string(start);
			return false;
		}

		if (value < INT_MIN || value > INT_MAX)
		{
			if (error != nullptr)
				*error = "integer out of range at byte " + std::to_string(start);
			return false;
		}

		out->push_back(static_cast<int>(value));
		position += static_cast<std::size_t>(end - begin);
	}

	return true;
}

bool MatchGuildFile(const std::string &name, const char *prefix, int *group,
	int *server)
{
	int parsedGroup = 0;
	int parsedServer = 0;
	int consumed = -1;
	const std::string pattern = std::string(prefix) + "%d_%d.txt%n";

	if (std::sscanf(name.c_str(), pattern.c_str(), &parsedGroup, &parsedServer,
			&consumed) != 2)
		return false;

	if (consumed != static_cast<int>(name.size()))
		return false;

	*group = parsedGroup;
	*server = parsedServer;
	return true;
}

std::string FileName(const std::string &path)
{
	return fs::path(path).filename().string();
}

} // namespace

bool LoadLegacyGuildTree(const std::string &directory, LegacyGuildTree *out,
	std::string *error)
{
	if (out == nullptr)
		return false;

	*out = LegacyGuildTree();

	const std::vector<std::string> files = ListFiles(fs::path(directory), error);

	if (error != nullptr && !error->empty())
		return false;

	if (files.empty())
	{
		out->lines.push_back("rejected " + directory + ": no legacy guild files");
		++out->rejected;
		return true;
	}

	std::map<std::pair<int, int>, LegacyGuildServer> servers;
	std::set<std::pair<int, int>> seenGuild;
	std::set<std::pair<int, int>> seenChallenge;
	std::set<int> groups;

	bool hasGuildInfo = false;
	bool hasTransfer = false;

	for (const std::string &path : files)
	{
		const std::string name = FileName(path);
		int group = 0;
		int server = 0;

		bool guildFile = MatchGuildFile(name, "Guild_", &group, &server);
		bool challengeFile = !guildFile
			&& MatchGuildFile(name, "Chall_", &group, &server);

		if (!guildFile && !challengeFile)
		{
			if (name == "GuildInfo")
				hasGuildInfo = true;
			else if (name == "Trans.txt")
				hasTransfer = true;
			continue;
		}

		if (group < 0 || group >= MAX_SERVERGROUP || server < 0 || server >= 16)
		{
			out->lines.push_back("rejected " + path + ": group " + std::to_string(group)
				+ " server " + std::to_string(server) + " out of range");
			++out->rejected;
			continue;
		}

		const std::pair<int, int> key(group, server);
		std::set<std::pair<int, int>> &seen = guildFile ? seenGuild : seenChallenge;

		if (seen.count(key) != 0)
		{
			out->lines.push_back("rejected " + path + ": duplicate guild file");
			++out->rejected;
			continue;
		}

		seen.insert(key);
		groups.insert(group);

		LegacyGuildServer &row = servers[key];
		row.group = group;
		row.server = server;

		std::vector<int> values;
		std::string parseError;

		if (!ParseInts(ReadAll(path), &values, &parseError))
		{
			out->lines.push_back("rejected " + path + ": " + parseError);
			++out->rejected;
			continue;
		}

		if (guildFile)
		{
			row.has_guild_file = true;

			if (values.size() != 26)
			{
				out->lines.push_back("rejected " + path + ": expected 26 integers, got "
					+ std::to_string(values.size()));
				row.has_guild_file = false;
				++out->rejected;
				continue;
			}

			row.guild_counter = values[0];

			if (row.guild_counter < 1 || row.guild_counter > 4096)
			{
				out->lines.push_back("rejected " + path + ": guild counter "
					+ std::to_string(row.guild_counter) + " out of range 1..4096");
				row.has_guild_file = false;
				++out->rejected;
				continue;
			}

			bool zoneError = false;

			for (int zone = 0; zone < 5; ++zone)
			{
				LegacyGuildZone &z = row.zones[zone];
				z.charge_guild = values[1 + zone];
				z.challenge_guild = values[6 + zone];
				z.city_tax = values[11 + zone];
				z.clan = values[16 + zone];
				z.victory = values[21 + zone];

				if (z.charge_guild < 0 || z.charge_guild > 65535
					|| z.challenge_guild < 0 || z.challenge_guild > 65535)
				{
					out->lines.push_back("rejected " + path + ": zone "
						+ std::to_string(zone) + " guild "
						+ std::to_string(z.charge_guild < 0 || z.charge_guild > 65535
							? z.charge_guild : z.challenge_guild) + " out of range");
					zoneError = true;
				}
				else if (z.city_tax < 0 || z.city_tax > 20)
				{
					out->lines.push_back("rejected " + path + ": zone "
						+ std::to_string(zone) + " city tax "
						+ std::to_string(z.city_tax) + " out of range 0..20");
					zoneError = true;
				}
				else if (z.clan < -128 || z.clan > 255)
				{
					out->lines.push_back("rejected " + path + ": zone "
						+ std::to_string(zone) + " clan "
						+ std::to_string(z.clan) + " out of range");
					zoneError = true;
				}
				else if (z.victory < 0 || z.victory > 4)
				{
					out->lines.push_back("rejected " + path + ": zone "
						+ std::to_string(zone) + " victory "
						+ std::to_string(z.victory) + " out of range 0..4");
					zoneError = true;
				}
			}

			if (zoneError)
			{
				row.has_guild_file = false;
				++out->rejected;
				continue;
			}
		}
		else
		{
			row.has_challenge_file = true;

			if (values.size() != 5)
			{
				out->lines.push_back("rejected " + path + ": expected 5 integers, got "
					+ std::to_string(values.size()));
				row.has_challenge_file = false;
				++out->rejected;
				continue;
			}

			bool moneyError = false;

			for (int zone = 0; zone < 5; ++zone)
			{
				if (values[zone] < 0)
				{
					out->lines.push_back("rejected " + path + ": zone "
						+ std::to_string(zone) + " challenge money "
						+ std::to_string(values[zone]) + " is negative");
					moneyError = true;
				}
				else
				{
					row.zones[zone].challenge_money = values[zone];
				}
			}

			if (moneyError)
			{
				row.has_challenge_file = false;
				++out->rejected;
				continue;
			}
		}
	}

	out->has_guild_info_file = hasGuildInfo;
	out->has_transfer_file = hasTransfer;
	out->groups.assign(groups.begin(), groups.end());

	for (auto &entry : servers)
		out->servers.push_back(entry.second);

	if (out->servers.empty())
	{
		out->lines.push_back("rejected " + directory + ": no guild state files");
		++out->rejected;
	}

	int importGroup = -1;

	if (out->groups.size() == 1)
		importGroup = out->groups[0];

	if (hasGuildInfo)
	{
		const fs::path path = fs::path(directory) / "GuildInfo";
		std::vector<unsigned char> bytes = ReadAll(path);

		if (importGroup < 0)
		{
			out->lines.push_back("rejected GuildInfo: cannot determine the server group");
			++out->rejected;
		}
		else if (bytes.size() != 65536 * sizeof(STRUCT_GUILDINFO))
		{
			out->lines.push_back("rejected GuildInfo: unexpected size "
				+ std::to_string(bytes.size()));
			++out->rejected;
		}
		else
		{
			for (int guild = 1; guild < 65536; ++guild)
			{
				STRUCT_GUILDINFO info;
				std::memcpy(&info, bytes.data() + guild * sizeof(info),
					sizeof(info));

				if (info.Fame == 0 && info.Clan == 0 && info.Citizen == 0)
					continue;

				LegacyGuildInfoRow row;
				row.group = importGroup;
				row.guild = guild;
				row.fame = info.Fame;
				row.clan = static_cast<unsigned char>(info.Clan);
				row.citizen = static_cast<unsigned char>(info.Citizen);
				out->info.push_back(row);
			}
		}
	}
	else
	{
		out->lines.push_back("defaulted GuildInfo: missing file");
		++out->defaulted;
	}

	if (hasTransfer)
	{
		const fs::path path = fs::path(directory) / "Trans.txt";
		std::vector<int> values;
		std::string parseError;

		if (!ParseInts(ReadAll(path), &values, &parseError))
		{
			out->lines.push_back("rejected Trans.txt: " + parseError);
			++out->rejected;
		}
		else if (importGroup < 0)
		{
			out->lines.push_back("rejected Trans.txt: cannot determine the server group");
			++out->rejected;
		}
		else if (values.empty())
		{
			out->lines.push_back("rejected Trans.txt: missing record count");
			++out->rejected;
		}
		else
		{
			const int count = values[0];

			if (count < 0 || count > MAX_TRANS
				|| values.size() != static_cast<std::size_t>(1 + count * 3))
			{
				out->lines.push_back("rejected Trans.txt: count "
					+ std::to_string(count) + " does not match the record data");
				++out->rejected;
			}
			else
			{
				for (int i = 0; i < count; ++i)
				{
					const int target = values[1 + i * 3];
					const int conn = values[2 + i * 3];
					const int guild = values[3 + i * 3];

					if (target != i + MAX_TRANS * 2 || conn < 0
						|| guild < 0 || guild > 65535)
					{
						out->lines.push_back("rejected Trans.txt record "
							+ std::to_string(i) + ": target " + std::to_string(target)
							+ " conn " + std::to_string(conn) + " guild "
							+ std::to_string(guild));
						++out->rejected;
						continue;
					}

					LegacyGuildTransferRow row;
					row.group = importGroup;
					row.sequence = i;
					row.source_conn = conn;
					row.source_guild = guild;
					out->transfers.push_back(row);
				}
			}
		}
	}
	else
	{
		out->lines.push_back("defaulted Trans.txt: missing file");
		++out->defaulted;
	}

	for (const LegacyGuildServer &server : out->servers)
	{
		const std::string prefix = "group " + std::to_string(server.group)
			+ " server " + std::to_string(server.server);

		if (server.has_guild_file)
		{
			out->lines.push_back("mapped guild_state " + prefix + " counter "
				+ std::to_string(server.guild_counter));
			++out->mapped;
		}
		else
		{
			out->lines.push_back("defaulted guild_state " + prefix
				+ " counter 1 (missing Guild file)");
			++out->defaulted;
		}

		if (server.has_challenge_file)
		{
			out->lines.push_back("mapped guild_zone " + prefix + " challenge bids");
			++out->mapped;
		}
		else
		{
			out->lines.push_back("defaulted guild_zone " + prefix
				+ " challenge bids (missing Chall file)");
			++out->defaulted;
		}
	}

	for (const LegacyGuildInfoRow &row : out->info)
	{
		out->lines.push_back("mapped guild_info group " + std::to_string(row.group)
			+ " guild " + std::to_string(row.guild) + " fame "
			+ std::to_string(row.fame) + " clan " + std::to_string(row.clan)
			+ " citizen " + std::to_string(row.citizen));
		++out->mapped;
	}

	for (const LegacyGuildTransferRow &row : out->transfers)
	{
		out->lines.push_back("mapped guild_transfer group "
			+ std::to_string(row.group) + " sequence "
			+ std::to_string(row.sequence) + " conn "
			+ std::to_string(row.source_conn) + " guild "
			+ std::to_string(row.source_guild));
		++out->mapped;
	}

	out->success = out->rejected == 0;
	return true;
}

} // namespace storage
