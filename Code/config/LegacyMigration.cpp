#include "LegacyMigration.h"

#include "RuntimeSettings.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>

namespace config
{
namespace
{

namespace fs = std::filesystem;

std::string Trim(const std::string &text)
{
	std::size_t begin = 0;
	std::size_t end = text.size();

	while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
		++begin;
	while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
		--end;

	return text.substr(begin, end - begin);
}

bool ReadLines(const fs::path &path, std::vector<std::string> *lines)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
		return false;

	std::string line;

	while (std::getline(stream, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();

		lines->push_back(line);
	}

	return true;
}

std::vector<std::string> Tokens(const std::string &line)
{
	std::vector<std::string> tokens;
	std::istringstream stream(line);
	std::string token;

	while (stream >> token)
		tokens.push_back(token);

	return tokens;
}

bool ParseInt(const std::string &text, std::int64_t *value)
{
	if (text.empty())
		return false;

	errno = 0;
	char *end = nullptr;
	const std::int64_t parsed = std::strtoll(text.c_str(), &end, 10);

	if (errno != 0 || end == text.c_str() || *end != '\0')
		return false;

	*value = parsed;
	return true;
}

bool IsIPv4(const std::string &text)
{
	return ParseIPv4(text, nullptr);
}

struct Reporter
{
	std::vector<MigrationEntry> entries;
	bool rejected = false;

	void Mapped(const std::string &key, const std::string &value,
		const std::string &source)
	{
		entries.push_back({ MigrationStatus::Mapped, key, value, source, "" });
	}

	void Defaulted(const std::string &key, const std::string &value,
		const std::string &source)
	{
		entries.push_back({ MigrationStatus::Defaulted, key, value, source, "" });
	}

	void Reject(const std::string &key, const std::string &value,
		const std::string &source, const std::string &note)
	{
		entries.push_back({ MigrationStatus::Rejected, key, value, source, note });
		rejected = true;
	}
};

bool AssignInteger(Reporter *report, const std::string &path,
	std::int32_t *target, const std::string &text, const std::string &source)
{
	std::int64_t value = 0;

	if (!ParseInt(text, &value))
	{
		report->Reject(path, text, source, "expected an integer");
		return false;
	}

	std::string error;

	if (!CheckInteger(path, value, &error))
	{
		report->Reject(path, text, source, error);
		return false;
	}

	*target = static_cast<std::int32_t>(value);
	report->Mapped(path, text, source);
	return true;
}

// ---------------------------------------------------------------------------
// Config.txt
// ---------------------------------------------------------------------------

bool ParseConfigTxt(const fs::path &tree, Settings *settings,
	RuntimeOverrides *runtime, Reporter *report)
{
	std::vector<std::string> lines;
	const fs::path path = tree / "Config.txt";

	if (!ReadLines(path, &lines))
		return true; // absent: every key defaults

	bool sawSapphire = false;

	for (const std::string &line : lines)
	{
		const std::string text = Trim(line);

		if (text.empty() || text[0] == '#')
			continue;

		const std::size_t split = text.find_first_of(" \t");
		const std::string key = split == std::string::npos
			? text : text.substr(0, split);
		const std::string value = split == std::string::npos
			? std::string() : Trim(text.substr(split + 1));

		if (key == "Sapphire")
		{
			sawSapphire = true;

			std::int64_t parsed = 0;

			if (!ParseInt(value, &parsed) || parsed < 1 || parsed > 64)
			{
				report->Reject("dbsrv.sapphire", value, "Config.txt",
					"expected a number between 1 and 64");
				continue;
			}

			runtime->has_sapphire = true;
			runtime->sapphire = static_cast<std::int32_t>(parsed);
			report->Mapped("dbsrv.sapphire", value, "Config.txt");
		}
		else if (key == "LastCapsule")
		{
			// The importer owns the capsule sequence; nothing to migrate.
		}
		else if (key == "PgHost")
		{
			settings->dbsrv.host = value;
			report->Mapped("dbsrv.host", value, "Config.txt");
		}
		else if (key == "PgPort")
		{
			AssignInteger(report, "dbsrv.port", &settings->dbsrv.port,
				value, "Config.txt");
		}
		else if (key == "PgDatabase")
		{
			settings->dbsrv.database = value;
			report->Mapped("dbsrv.database", value, "Config.txt");
		}
		else if (key == "PgUser")
		{
			settings->dbsrv.user = value;
			report->Mapped("dbsrv.user", value, "Config.txt");
		}
		else if (key == "PgSslMode")
		{
			std::string error;

			if (!CheckString("dbsrv.sslmode", value, &error))
			{
				report->Reject("dbsrv.sslmode", value, "Config.txt", error);
				continue;
			}

			settings->dbsrv.sslmode = value;
			report->Mapped("dbsrv.sslmode", value, "Config.txt");
		}
		else if (key == "BcryptCost")
		{
			AssignInteger(report, "dbsrv.bcrypt_cost", &settings->dbsrv.bcrypt_cost,
				value, "Config.txt");
		}
		else if (key == "AuthMaxFailures")
		{
			AssignInteger(report, "dbsrv.auth_max_failures",
				&settings->dbsrv.auth_max_failures, value, "Config.txt");
		}
		else if (key == "AuthLockoutSeconds")
		{
			AssignInteger(report, "dbsrv.auth_lockout_seconds",
				&settings->dbsrv.auth_lockout_seconds, value, "Config.txt");
		}
		else if (key == "PgConnectTimeout")
		{
			AssignInteger(report, "dbsrv.connect_timeout_seconds",
				&settings->dbsrv.connect_timeout_seconds, value, "Config.txt");
		}
		else if (key == "PgStatementTimeoutMs")
		{
			AssignInteger(report, "dbsrv.statement_timeout_ms",
				&settings->dbsrv.statement_timeout_ms, value, "Config.txt");
		}
		else if (key == "PgLockTimeoutMs")
		{
			AssignInteger(report, "dbsrv.lock_timeout_ms",
				&settings->dbsrv.lock_timeout_ms, value, "Config.txt");
		}
	}

	if (!sawSapphire)
	{
		runtime->has_sapphire = true;
		runtime->sapphire = 8;
		report->Defaulted("dbsrv.sapphire", "8", "Config.txt");
	}

	return true;
}

// ---------------------------------------------------------------------------
// serverlist.txt
// ---------------------------------------------------------------------------

bool ParseServerList(const fs::path &tree, Settings *settings, Reporter *report)
{
	std::vector<std::string> lines;
	const fs::path path = tree / "serverlist.txt";

	if (!ReadLines(path, &lines))
	{
		report->Reject("server_list.groups", "", "serverlist.txt",
			"file is missing; the server list cannot be inferred");
		return false;
	}

	struct Entry
	{
		int group = -1;
		int number = -1;
		std::string address;
	};

	std::vector<Entry> entries;
	int maxGroup = -1;

	for (const std::string &line : lines)
	{
		const std::string text = Trim(line);

		if (text.empty() || text[0] == '#')
			continue;

		const std::vector<std::string> tokens = Tokens(text);

		if (tokens.size() < 3)
		{
			report->Reject("server_list", text, "serverlist.txt",
				"expected 'group number address'");
			continue;
		}

		std::int64_t group = 0;
		std::int64_t number = 0;

		if (!ParseInt(tokens[0], &group) || group < 0
			|| group >= kMaxServerGroups)
		{
			report->Reject("server_list", text, "serverlist.txt",
				"group must be 0-" + std::to_string(kMaxServerGroups - 1));
			continue;
		}

		if (!ParseInt(tokens[1], &number) || number < 0
			|| number > kMaxGameServersPerGroup)
		{
			report->Reject("server_list", text, "serverlist.txt",
				"server number must be 0-"
				+ std::to_string(kMaxGameServersPerGroup));
			continue;
		}

		if (!IsIPv4(tokens[2]))
		{
			report->Reject("server_list", text, "serverlist.txt",
				"address is not an IPv4 address");
			continue;
		}

		entries.push_back({ static_cast<int>(group), static_cast<int>(number),
			tokens[2] });
		maxGroup = std::max(maxGroup, static_cast<int>(group));
	}

	if (report->rejected)
		return false;

	if (maxGroup < 0)
	{
		report->Reject("server_list.groups", "", "serverlist.txt",
			"the file has no server-list entries");
		return false;
	}

	settings->server_list.groups.clear();

	for (int group = 0; group <= maxGroup; ++group)
	{
		ServerGroup output;
		std::vector<std::string> gameServers;

		for (const Entry &entry : entries)
		{
			if (entry.group != group)
				continue;

			if (entry.number == 0)
			{
				if (!output.address.empty())
				{
					report->Reject("server_list.groups[" + std::to_string(group)
						+ "].address", entry.address, "serverlist.txt",
						"duplicate group address");
					continue;
				}

				output.address = entry.address;
			}
			else
			{
				if (static_cast<int>(gameServers.size()) < entry.number)
					gameServers.resize(entry.number);

				gameServers[entry.number - 1] = entry.address;
			}
		}

		if (output.address.empty())
		{
			report->Reject("server_list.groups[" + std::to_string(group)
				+ "].address", "", "serverlist.txt",
				"group has no own address");
			continue;
		}

		for (std::size_t i = 0; i < gameServers.size(); ++i)
		{
			if (gameServers[i].empty())
			{
				report->Reject("server_list.groups[" + std::to_string(group)
					+ "].game_servers[" + std::to_string(i) + "]",
					"", "serverlist.txt",
					"server numbers must be contiguous from 1");
				break;
			}

			report->Mapped("server_list.groups[" + std::to_string(group)
				+ "].game_servers[" + std::to_string(i) + "]",
				gameServers[i], "serverlist.txt");
		}

		report->Mapped("server_list.groups[" + std::to_string(group)
			+ "].address", output.address, "serverlist.txt");

		output.game_servers = std::move(gameServers);
		settings->server_list.groups.push_back(std::move(output));
	}

	return !report->rejected;
}

// ---------------------------------------------------------------------------
// localip.txt / biserver.txt / redirect.txt
// ---------------------------------------------------------------------------

void ParseLocalIp(const fs::path &tree, Settings *settings, Reporter *report)
{
	std::vector<std::string> lines;
	const fs::path path = tree / "localip.txt";

	if (ReadLines(path, &lines))
	{
		for (const std::string &line : lines)
		{
			const std::string text = Trim(line);

			if (text.empty())
				continue;

			const std::vector<std::string> tokens = Tokens(text);

			if (tokens.empty() || !IsIPv4(tokens[0]))
			{
				report->Reject("tmsrv.local_ip", text, "localip.txt",
					"expected an IPv4 address");
				return;
			}

			settings->tmsrv.local_ip = tokens[0];
			report->Mapped("tmsrv.local_ip", tokens[0], "localip.txt");
			return;
		}
	}

	// Fall back to the first configured game server, otherwise loopback.
	const ServerGroup *first = nullptr;

	for (const ServerGroup &group : settings->server_list.groups)
	{
		if (!group.game_servers.empty())
		{
			first = &group;
			break;
		}
	}

	settings->tmsrv.local_ip = first != nullptr
		? first->game_servers.front() : "127.0.0.1";
	report->Defaulted("tmsrv.local_ip", settings->tmsrv.local_ip,
		"localip.txt");
}

void ParseBilling(const fs::path &tree, Settings *settings, Reporter *report)
{
	std::vector<std::string> lines;
	const fs::path path = tree / "biserver.txt";

	if (!ReadLines(path, &lines))
	{
		report->Defaulted("tmsrv.billing", "disabled", "biserver.txt");
		return;
	}

	for (const std::string &line : lines)
	{
		const std::string text = Trim(line);

		if (text.empty())
			continue;

		const std::vector<std::string> tokens = Tokens(text);

		if (tokens.size() < 2)
		{
			report->Reject("tmsrv.billing", text, "biserver.txt",
				"expected 'host port'");
			return;
		}

		std::int64_t port = 0;

		if (!ParseInt(tokens[1], &port) || port < 1 || port > 65535)
		{
			report->Reject("tmsrv.billing.port", tokens[1], "biserver.txt",
				"expected a number between 1 and 65535");
			return;
		}

		settings->tmsrv.billing.enabled = true;
		settings->tmsrv.billing.host = tokens[0];
		settings->tmsrv.billing.port = static_cast<std::int32_t>(port);
		report->Mapped("tmsrv.billing", text, "biserver.txt");
		return;
	}

	report->Defaulted("tmsrv.billing", "disabled", "biserver.txt");
}

void ParseRedirect(const fs::path &tree, Settings *settings,
	const Environment &env, Reporter *report)
{
	std::vector<std::string> lines;
	const fs::path path = tree / "redirect.txt";

	if (!ReadLines(path, &lines))
	{
		report->Defaulted("dbsrv.redirect", "disabled", "redirect.txt");
		return;
	}

	for (const std::string &line : lines)
	{
		const std::string text = Trim(line);

		if (text.empty())
			continue;

		const std::vector<std::string> tokens = Tokens(text);

		if (tokens.size() < 4)
		{
			report->Reject("dbsrv.redirect", text, "redirect.txt",
				"expected 'host port client-id password'");
			return;
		}

		std::int64_t port = 0;

		if (!ParseInt(tokens[1], &port) || port < 1 || port > 65535)
		{
			report->Reject("dbsrv.redirect.port", tokens[1], "redirect.txt",
				"expected a number between 1 and 65535");
			return;
		}

		settings->dbsrv.redirect.enabled = true;
		settings->dbsrv.redirect.host = tokens[0];
		settings->dbsrv.redirect.port = static_cast<std::int32_t>(port);
		settings->dbsrv.redirect.client_id = tokens[2];
		report->Mapped("dbsrv.redirect", tokens[0] + " " + tokens[1] + " "
			+ tokens[2], "redirect.txt");
		report->Mapped("dbsrv.redirect.enabled", "true", "redirect.txt");
		report->Mapped("dbsrv.redirect.host", tokens[0], "redirect.txt");
		report->Mapped("dbsrv.redirect.port", tokens[1], "redirect.txt");
		report->Mapped("dbsrv.redirect.client_id", tokens[2], "redirect.txt");

		// The password is not representable in the document.
		const auto password = env.find("W2PP_REDIRECT_PASSWORD");

		if (password == env.end() || password->second.empty())
		{
			report->Reject("W2PP_REDIRECT_PASSWORD", "(redacted)",
				"redirect.txt",
				"the redirect password must be supplied through the environment");
		}
		else
		{
			report->Mapped("W2PP_REDIRECT_PASSWORD", "(from environment)",
				"environment");
		}

		return;
	}

	report->Defaulted("dbsrv.redirect", "disabled", "redirect.txt");
}

// ---------------------------------------------------------------------------
// gameconfig.txt
// ---------------------------------------------------------------------------

std::int32_t IntToken(const std::vector<std::string> &tokens,
	std::size_t index)
{
	std::int64_t value = 0;
	ParseInt(tokens[index], &value);

	// Keep the parse in TOML's integer domain and saturate only at the int32
	// boundary; the per-key validation below then rejects the out-of-range
	// value with the real accepted range.
	if (value < std::numeric_limits<std::int32_t>::min())
		return std::numeric_limits<std::int32_t>::min();
	if (value > std::numeric_limits<std::int32_t>::max())
		return std::numeric_limits<std::int32_t>::max();

	return static_cast<std::int32_t>(value);
}

bool ParseGameConfig(const fs::path &tree, Settings *settings, Reporter *report)
{
	std::vector<std::string> lines;
	const fs::path path = tree / "gameconfig.txt";

	if (!ReadLines(path, &lines))
		return true; // absent: defaults apply

	std::vector<std::string> content;

	for (const std::string &line : lines)
	{
		const std::string text = Trim(line);

		if (!text.empty())
			content.push_back(text);
	}

	std::size_t index = 0;
	GameSettings &game = settings->tmsrv.game;

	auto reject = [&](const std::string &note) -> bool
	{
		report->Reject("tmsrv.game", "", "gameconfig.txt", note);
		return false;
	};

	auto next = [&]() -> const std::string *
	{
		if (index >= content.size())
			return nullptr;

		return &content[index++];
	};

	if (const std::string *header = next(); header == nullptr
		|| *header != "Drop Item Event Settings:")
		return reject("missing 'Drop Item Event Settings:' header");

	const std::string *line = next();
	std::vector<std::string> tokens = line == nullptr
		? std::vector<std::string>() : Tokens(*line);

	if (tokens.size() < 15 || tokens[0] != "evindex"
		|| tokens[2] != "evdelete" || tokens[4] != "evon"
		|| tokens[6] != "evitem" || tokens[8] != "evrate"
		|| tokens[10] != "evstart")
		return reject("malformed drop-item event line");

	game.ev_index = IntToken(tokens, 1);
	game.ev_delete = IntToken(tokens, 3);
	game.ev_on = IntToken(tokens, 5);
	game.ev_item = IntToken(tokens, 7);
	game.ev_rate = IntToken(tokens, 9);
	game.ev_start_index = IntToken(tokens, 11);
	game.ev_current_index = IntToken(tokens, 12);
	game.ev_end_index = IntToken(tokens, 13);
	game.ev_notice = IntToken(tokens, 14);

	if (const std::string *etc = next(); etc == nullptr
		|| *etc != "Etc Event Settings:")
		return reject("missing 'Etc Event Settings:' header");

	line = next();
	tokens = line == nullptr ? std::vector<std::string>() : Tokens(*line);

	if (tokens.size() < 9 || tokens[0] != "double"
		|| tokens[2] != "deadpoint" || tokens[4] != "dungeonevent"
		|| tokens[6] != "statsapphire")
		return reject("malformed etc-event line");

	game.double_mode = IntToken(tokens, 1);
	game.dead_point = IntToken(tokens, 3);
	game.dungeon_event = IntToken(tokens, 5);
	game.stat_sapphire = IntToken(tokens, 7);

	if (tokens.size() >= 10)
		game.battle_royal_item = IntToken(tokens, 9);

	if (const std::string *billing = next(); billing == nullptr
		|| *billing != "Billing Settings:")
		return reject("missing 'Billing Settings:' header");

	line = next();
	tokens = line == nullptr ? std::vector<std::string>() : Tokens(*line);

	if (tokens.size() < 12 || tokens[0] != "billmode"
		|| tokens[2] != "freeexp" || tokens[4] != "charselbill"
		|| tokens[6] != "potioncount" || tokens[8] != "partybonus"
		|| tokens[10] != "guildboard")
		return reject("malformed billing line");

	game.bill_mode = IntToken(tokens, 1);
	game.free_exp = IntToken(tokens, 3);
	game.charsel_bill = IntToken(tokens, 5);
	game.potion_count = IntToken(tokens, 7);
	game.party_bonus = IntToken(tokens, 9);
	game.guild_board = IntToken(tokens, 11);

	if (const std::string *drop = next(); drop == nullptr
		|| *drop != "Item Drop Bonus Settings:")
		return reject("missing 'Item Drop Bonus Settings:' header");

	for (int row = 0; row < 4; ++row)
	{
		line = next();
		tokens = line == nullptr ? std::vector<std::string>() : Tokens(*line);

		if (tokens.size() < 16)
			return reject("drop-bonus row " + std::to_string(row + 1)
				+ " has fewer than 16 values");

		for (int column = 0; column < 16; ++column)
			game.drop_bonus[row * 16 + column] = IntToken(tokens, column);
	}

	if (const std::string *treasure = next(); treasure == nullptr
		|| *treasure != "Treasure Settings:")
		return reject("missing 'Treasure Settings:' header");

	for (int slot = 0; slot < kTreasureSlots; ++slot)
	{
		line = next();
		tokens = line == nullptr ? std::vector<std::string>() : Tokens(*line);

		if (tokens.size() < 26)
			return reject("treasure entry " + std::to_string(slot + 1)
				+ " has fewer than 26 item values");

		TreasureEntry &entry = game.treasure[slot];
		entry.source = IntToken(tokens, 0);

		for (int target = 0; target < kTreasureTargets; ++target)
		{
			entry.index[target] = IntToken(tokens, 1 + target * 5);
			entry.effect1[target] = IntToken(tokens, 2 + target * 5);
			entry.value1[target] = IntToken(tokens, 3 + target * 5);
			entry.effect2[target] = IntToken(tokens, 4 + target * 5);
			entry.value2[target] = IntToken(tokens, 5 + target * 5);
		}

		line = next();
		tokens = line == nullptr ? std::vector<std::string>() : Tokens(*line);

		if (tokens.size() < kTreasureTargets)
			return reject("treasure entry " + std::to_string(slot + 1)
				+ " has fewer than 5 rate values");

		for (int target = 0; target < kTreasureTargets; ++target)
			entry.rates[target] = IntToken(tokens, target);
	}

	if (const std::string *etc = next(); etc == nullptr || *etc != "Etc Settings:")
		return reject("missing 'Etc Settings:' header");

	line = next();
	tokens = line == nullptr ? std::vector<std::string>() : Tokens(*line);

	if (tokens.size() < 16 || tokens[0] != "partydif"
		|| tokens[2] != "kefrastatus" || tokens[4] != "GTorreHour"
		|| tokens[6] != "RVRHour" || tokens[8] != "DropItem"
		|| tokens[10] != "BRHour" || tokens[12] != "maxNightmare"
		|| tokens[14] != "PotionDelay")
		return reject("malformed etc line");

	game.party_dif = IntToken(tokens, 1);
	game.kefra_status = IntToken(tokens, 3);
	game.g_torre_hour = IntToken(tokens, 5);
	game.rvr_hour = IntToken(tokens, 7);
	game.drop_item = IntToken(tokens, 9);
	game.br_hour = IntToken(tokens, 11);
	game.max_nightmare = IntToken(tokens, 13);
	game.potion_delay = IntToken(tokens, 15);

	return true;
}

// ---------------------------------------------------------------------------
// Validation and reporting
// ---------------------------------------------------------------------------

bool ValidateGame(Settings *settings, Reporter *report)
{
	GameSettings &game = settings->tmsrv.game;

	auto check = [&](const std::string &path, std::int32_t value) -> bool
	{
		std::string error;

		if (!CheckInteger(path, value, &error))
		{
			report->Reject(path, std::to_string(value), "gameconfig.txt",
				error);
			return false;
		}

		report->Mapped(path, std::to_string(value), "gameconfig.txt");
		return true;
	};

	bool ok = true;

	ok &= check("tmsrv.game.ev_index", game.ev_index);
	ok &= check("tmsrv.game.ev_delete", game.ev_delete);
	ok &= check("tmsrv.game.ev_on", game.ev_on);
	ok &= check("tmsrv.game.ev_item", game.ev_item);
	ok &= check("tmsrv.game.ev_rate", game.ev_rate);
	ok &= check("tmsrv.game.ev_start_index", game.ev_start_index);
	ok &= check("tmsrv.game.ev_current_index", game.ev_current_index);
	ok &= check("tmsrv.game.ev_end_index", game.ev_end_index);
	ok &= check("tmsrv.game.ev_notice", game.ev_notice);
	ok &= check("tmsrv.game.double_mode", game.double_mode);
	ok &= check("tmsrv.game.dead_point", game.dead_point);
	ok &= check("tmsrv.game.dungeon_event", game.dungeon_event);
	ok &= check("tmsrv.game.stat_sapphire", game.stat_sapphire);
	ok &= check("tmsrv.game.battle_royal_item", game.battle_royal_item);
	ok &= check("tmsrv.game.bill_mode", game.bill_mode);
	ok &= check("tmsrv.game.free_exp", game.free_exp);
	ok &= check("tmsrv.game.charsel_bill", game.charsel_bill);
	ok &= check("tmsrv.game.potion_count", game.potion_count);
	ok &= check("tmsrv.game.party_bonus", game.party_bonus);
	ok &= check("tmsrv.game.guild_board", game.guild_board);
	ok &= check("tmsrv.game.party_dif", game.party_dif);
	ok &= check("tmsrv.game.kefra_status", game.kefra_status);
	ok &= check("tmsrv.game.g_torre_hour", game.g_torre_hour);
	ok &= check("tmsrv.game.rvr_hour", game.rvr_hour);
	ok &= check("tmsrv.game.drop_item", game.drop_item);
	ok &= check("tmsrv.game.br_hour", game.br_hour);
	ok &= check("tmsrv.game.max_nightmare", game.max_nightmare);
	ok &= check("tmsrv.game.potion_delay", game.potion_delay);

	for (int i = 0; i < kDropBonusCount; ++i)
	{
		if (game.drop_bonus[i] < 0 || game.drop_bonus[i] > 9999)
		{
			report->Reject("tmsrv.game.drop_bonus[" + std::to_string(i) + "]",
				std::to_string(game.drop_bonus[i]), "gameconfig.txt",
				"value is outside 0-9999");
			ok = false;
		}
	}

	report->Mapped("tmsrv.game.drop_bonus", "(64 values)", "gameconfig.txt");

	for (int slot = 0; slot < kTreasureSlots; ++slot)
	{
		const TreasureEntry &entry = game.treasure[slot];
		const std::string prefix = "tmsrv.game.treasure[" + std::to_string(slot)
			+ "].";

		report->Mapped(prefix + "source", std::to_string(entry.source),
			"gameconfig.txt");

		if (entry.source < 0 || entry.source > 65535)
		{
			report->Reject(prefix + "source", std::to_string(entry.source),
				"gameconfig.txt", "value is outside 0-65535");
			ok = false;
		}

		for (int target = 0; target < kTreasureTargets; ++target)
		{
			if (entry.index[target] < 0 || entry.index[target] > 65535
				|| entry.effect1[target] < 0 || entry.effect1[target] > 255
				|| entry.value1[target] < 0 || entry.value1[target] > 32767
				|| entry.effect2[target] < 0 || entry.effect2[target] > 255
				|| entry.value2[target] < 0 || entry.value2[target] > 32767
				|| entry.rates[target] < 0 || entry.rates[target] > 1000000)
			{
				report->Reject(prefix + "index[" + std::to_string(target)
					+ "]", std::to_string(entry.index[target]),
					"gameconfig.txt", "treasure value is outside its range");
				ok = false;
			}
		}
	}

	return ok;
}

void ReportDefaultsFor(const std::set<std::string> &mapped, Reporter *report)
{
	std::size_t count = 0;
	const KeySpec *keys = SettingsKeys(&count);

	for (std::size_t i = 0; i < count; ++i)
	{
		const KeySpec &spec = keys[i];
		const std::string path = spec.path;

		const bool relevant = path.rfind("dbsrv.", 0) == 0
			&& path != "dbsrv.redirect"
			|| path.rfind("tmsrv.game.", 0) == 0;

		if (!relevant || mapped.count(path) != 0)
			continue;

		if (spec.kind == ValueKind::Table || spec.kind == ValueKind::TableArray)
			continue;

		if (spec.default_text == nullptr || spec.default_text[0] == '\0')
			continue;

		report->Defaulted(path, spec.default_text, "defaults");
	}
}

} // namespace

std::string MigrationEntry::Text() const
{
	const char *label = status == MigrationStatus::Mapped ? "mapped"
		: status == MigrationStatus::Defaulted ? "defaulted" : "rejected";

	std::string text = std::string(label) + " " + key;

	if (!value.empty())
		text += " = " + value;

	if (!source.empty())
		text += " (" + source + ")";

	if (!note.empty())
		text += ": " + note;

	return text;
}

std::int32_t MigrationResult::Mapped() const
{
	return static_cast<std::int32_t>(std::count_if(entries.begin(), entries.end(),
		[](const MigrationEntry &entry)
		{
			return entry.status == MigrationStatus::Mapped;
		}));
}

std::int32_t MigrationResult::Defaulted() const
{
	return static_cast<std::int32_t>(std::count_if(entries.begin(), entries.end(),
		[](const MigrationEntry &entry)
		{
			return entry.status == MigrationStatus::Defaulted;
		}));
}

std::int32_t MigrationResult::Rejected() const
{
	return static_cast<std::int32_t>(std::count_if(entries.begin(), entries.end(),
		[](const MigrationEntry &entry)
		{
			return entry.status == MigrationStatus::Rejected;
		}));
}

std::string MigrationResult::Summary() const
{
	return "mapped=" + std::to_string(Mapped())
		+ " defaulted=" + std::to_string(Defaulted())
		+ " rejected=" + std::to_string(Rejected())
		+ " result=" + (success ? "complete" : "failed");
}

MigrationResult MigrateLegacy(const MigrationOptions &options,
	const Environment &env)
{
	MigrationResult result;

	if (options.source.empty())
	{
		result.error = "migration: --source is required";
		return result;
	}

	const fs::path tree(options.source);
	const fs::path output = options.output.empty() ? tree : fs::path(options.output);

	std::error_code code;

	if (!fs::is_directory(tree, code))
	{
		result.error = "migration: source directory not found: "
			+ tree.string();
		return result;
	}

	const fs::path settingsPath = output / "settings.toml";
	const fs::path dbRuntimePath = output / RuntimeFileName(ProcessKind::DbServer);
	const fs::path tmRuntimePath = output / RuntimeFileName(ProcessKind::GameServer);

	Reporter report;

	Settings settings;
	RuntimeOverrides runtime;
	runtime.has_game = true;

	bool outputExists = false;

	if (fs::exists(settingsPath, code) || fs::exists(dbRuntimePath, code)
		|| fs::exists(tmRuntimePath, code))
	{
		outputExists = true;
		report.Reject("settings.toml", "", settingsPath.string(),
			"an output file already exists; refusing to overwrite");
	}

	ParseConfigTxt(tree, &settings, &runtime, &report);
	const bool serverListOk = ParseServerList(tree, &settings, &report);
	ParseLocalIp(tree, &settings, &report);
	ParseBilling(tree, &settings, &report);
	ParseRedirect(tree, &settings, env, &report);

	const bool gameParsed = ParseGameConfig(tree, &settings, &report);

	if (gameParsed)
		ValidateGame(&settings, &report);

	runtime.game = settings.tmsrv.game;

	std::set<std::string> mapped;

	for (const MigrationEntry &entry : report.entries)
	{
		if (entry.status == MigrationStatus::Mapped)
			mapped.insert(entry.key);
	}

	ReportDefaultsFor(mapped, &report);

	result.entries = report.entries;

	if (report.rejected || !serverListOk)
	{
		result.success = false;
		result.error = outputExists
			? "migration: output files already exist; refusing to overwrite"
			: "migration: rejected legacy values; no files were written";
		return result;
	}

	if (options.dry_run)
	{
		result.success = true;
		return result;
	}

	if (!fs::is_directory(output, code))
	{
		fs::create_directories(output, code);

		if (code)
		{
			result.error = "migration: cannot create " + output.string()
				+ ": " + code.message();
			return result;
		}
	}

	std::string error;

	// Each process owns its own overrides document, so the sapphire value and
	// the gameplay values land in separate files.
	RuntimeOverrides dbRuntime;
	dbRuntime.has_sapphire = runtime.has_sapphire;
	dbRuntime.sapphire = runtime.sapphire;

	RuntimeOverrides tmRuntime;
	tmRuntime.has_game = runtime.has_game;
	tmRuntime.game = runtime.game;

	if (!SaveRuntime(dbRuntime, dbRuntimePath.string(), &error))
	{
		result.error = "migration: " + error;
		return result;
	}

	result.wrote_db_runtime = true;

	if (!SaveRuntime(tmRuntime, tmRuntimePath.string(), &error))
	{
		result.error = "migration: " + error;
		return result;
	}

	result.wrote_tm_runtime = true;

	if (!Save(settings, settingsPath.string(), &error))
	{
		result.error = "migration: " + error;
		return result;
	}

	result.wrote_settings = true;
	result.success = true;
	return result;
}

} // namespace config
