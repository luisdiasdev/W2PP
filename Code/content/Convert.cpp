#include "Convert.h"

#include "Loader.h"
#include "Manifest.h"
#include "MobFile.h"
#include "Packs.h"
#include "Serialize.h"
#include "Sha256.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

namespace content
{
namespace
{

std::string Upper(const std::string &text)
{
	std::string out = text;

	for (char &character : out)
	{
		const unsigned char byte = static_cast<unsigned char>(character);

		if (byte < 0x80)
			character = static_cast<char>(std::toupper(byte));
	}

	return out;
}

std::string Lower(const std::string &text)
{
	std::string out = text;

	for (char &character : out)
	{
		const unsigned char byte = static_cast<unsigned char>(character);

		if (byte < 0x80)
			character = static_cast<char>(std::tolower(byte));
	}

	return out;
}

bool ReadText(const std::string &path, std::string *text)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
		return false;

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	*text = buffer.str();
	return true;
}

bool ReadBinary(const std::string &path, std::vector<unsigned char> *bytes)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
		return false;

	stream.seekg(0, std::ios::end);
	const std::streamoff size = stream.tellg();

	if (size < 0)
		return false;

	stream.seekg(0, std::ios::beg);
	bytes->assign(static_cast<std::size_t>(size), 0);

	if (size > 0)
	{
		stream.read(reinterpret_cast<char *>(bytes->data()),
			static_cast<std::streamsize>(size));
	}

	return stream.gcount() == size;
}

std::vector<std::string> Lines(const std::string &text)
{
	std::vector<std::string> lines;
	std::istringstream stream(text);
	std::string line;

	while (std::getline(stream, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();

		lines.push_back(line);
	}

	return lines;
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

	char *end = nullptr;
	const long long parsed = std::strtoll(text.c_str(), &end, 10);

	if (end == text.c_str() || *end != '\0')
		return false;

	*value = parsed;
	return true;
}

void Add(ConvertResult *result, const std::string &file,
	const std::string &record, const std::string &status,
	const std::string &message)
{
	RecordReport report;
	report.file = file;
	report.record = record;
	report.status = status;
	report.message = message;
	result->reports.push_back(report);

	if (status == "mapped")
		result->mapped++;
	else if (status == "defaulted")
		result->defaulted++;
	else
		result->rejected++;
}

RatesData DefaultRates()
{
	RatesData rates;
	rates.po = { 100, 100, 100, 85, 70, 40, 10, 0, 0, 0, 0, 0 };
	rates.pl = { 100, 100, 100, 100, 100, 80, 70, 70, 50, 60, 0, 0 };
	rates.po_grade.fill(1);
	rates.pl_grade.fill(1);

	rates.exp =
	{{
		{{ 1000, 500 }},
		{{ 2000, 1000 }},
		{{ 3000, 1500 }},
		{{ 4000, 2000 }},
		{{ 5000, 2500 }}
	}};

	rates.coin = { 2000, 4000, 6000, 8000, 10000 };
	rates.level =
	{{
		{{ 39, 115, 39, 115 }},
		{{ 115, 190, 115, 190 }},
		{{ 190, 265, 190, 265 }},
		{{ 265, 320, 265, 320 }},
		{{ 320, 350, 320, 350 }}
	}};

	rates.ehre = { 0, 100, 100, 40, 10, 10, 100, 100, 100, 100 };
	rates.odin = { 0, 35, 100, 40, 10, 10, 100, 100, 100, 100, 100, 100 };
	rates.item_sanc = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 15 };
	rates.item_sanc_minus = { 2, 3, 4, 5 };
	rates.anvil_chance = { 2, 4, 10 };
	rates.tiny_base = 15;
	rates.shany_base = 35;
	rates.ailyn_base = 10;
	rates.agatha_base = 15;
	return rates;
}

struct ConvertContext
{
	ConvertResult *result = nullptr;
	bool effects = false;
	bool guilds = false;
	bool init_items = false;
	bool rates = false;
	bool level_items = false;
	bool castle_quests = false;
	bool items = false;
	bool skills = false;
	bool messages = false;
	bool mob_names = false;
	bool mobs = false;
	bool summons = false;
	bool base_mobs = false;
	bool spawns = false;
	bool merchants = false;
	bool maps = false;
};

// ---------------------------------------------------------------------------
// ItemEffect.h
// ---------------------------------------------------------------------------

void ConvertEffects(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "ItemEffect.h";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy effects header is missing");
		return;
	}

	std::vector<EffectEntry> effects;
	std::set<std::int32_t> ids;
	std::set<std::string> names;

	for (const std::string &line : Lines(text))
	{
		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty() || tokens[0] != "#define")
			continue;

		if (tokens.size() < 3)
		{
			Add(context->result, file, line, "rejected",
				"malformed #define");
			continue;
		}

		const std::string &name = tokens[1];
		std::int64_t value = 0;

		if (!ParseInt(tokens[2], &value) || value < 0
			|| value >= kMaxEffectIndex)
		{
			Add(context->result, file, name, "rejected",
				"effect id is outside 0-" + std::to_string(kMaxEffectIndex - 1));
			continue;
		}

		if (name.empty()
			|| static_cast<std::int32_t>(name.size()) >= kEffectNameLength)
		{
			Add(context->result, file, name, "rejected",
				"effect name exceeds " + std::to_string(kEffectNameLength - 1)
					+ " bytes");
			continue;
		}

		if (!ids.insert(static_cast<std::int32_t>(value)).second)
		{
			Add(context->result, file, name, "rejected",
				"duplicate effect id " + std::to_string(value));
			continue;
		}

		if (!names.insert(name).second)
		{
			Add(context->result, file, name, "rejected",
				"duplicate effect name");
			continue;
		}

		EffectEntry entry;
		entry.id = static_cast<std::int32_t>(value);
		entry.name = name;
		effects.push_back(std::move(entry));
		Add(context->result, file, name, "mapped",
			"id " + std::to_string(value));
	}

	std::sort(effects.begin(), effects.end(),
		[](const EffectEntry &left, const EffectEntry &right)
		{
			return left.id < right.id;
		});

	context->result->snapshot.effects = std::move(effects);
	context->result->snapshot.has_effects = true;
	context->effects = true;
}

// ---------------------------------------------------------------------------
// Guilds.txt
// ---------------------------------------------------------------------------

void ConvertGuilds(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "Guilds.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy guild file is missing");
		return;
	}

	std::vector<GuildEntry> guilds;

	for (const std::string &line : Lines(text))
	{
		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		std::int64_t group = -1;
		std::int64_t server = -1;
		std::int64_t guild = -1;

		if (tokens.size() < 4 || !ParseInt(tokens[0], &group)
			|| !ParseInt(tokens[1], &server) || !ParseInt(tokens[2], &guild))
		{
			Add(context->result, file, line, "rejected",
				"expected group server guild name [name ...]");
			continue;
		}

		if (group < 0 || group >= kMaxGuildGroups || server < 0
			|| server >= kMaxGuildServers || guild < 0 || guild >= kMaxGuilds)
		{
			Add(context->result, file, line, "rejected",
				"guild key is outside the supported ranges");
			continue;
		}

		GuildEntry entry;
		entry.group = static_cast<std::int32_t>(group);
		entry.server = static_cast<std::int32_t>(server);
		entry.guild = static_cast<std::int32_t>(guild);

		const std::size_t count = std::min<std::size_t>(4, tokens.size() - 3);

		for (std::size_t i = 0; i < count; ++i)
		{
			const std::string &name = tokens[3 + i];

			if (static_cast<std::int32_t>(name.size()) > kGuildNameLength - 1)
			{
				Add(context->result, file, line, "rejected",
					"client-facing name exceeds "
						+ std::to_string(kGuildNameLength - 1) + " bytes");
				entry.names[0].clear();
				break;
			}

			entry.names[i] = name;
		}

		if (entry.names[0].empty())
			continue;

		auto found = std::find_if(guilds.begin(), guilds.end(),
			[&entry](const GuildEntry &existing)
			{
				return existing.group == entry.group
					&& existing.server == entry.server
					&& existing.guild == entry.guild;
			});

		if (found != guilds.end())
		{
			*found = entry;
			Add(context->result, file, line, "defaulted",
				"duplicate guild key resolved to the last line");
		}
		else
		{
			guilds.push_back(entry);
			Add(context->result, file, line, "mapped",
				"group " + std::to_string(entry.group) + " server "
					+ std::to_string(entry.server) + " guild "
					+ std::to_string(entry.guild));
		}
	}

	std::sort(guilds.begin(), guilds.end(),
		[](const GuildEntry &left, const GuildEntry &right)
		{
			return std::tie(left.group, left.server, left.guild)
				< std::tie(right.group, right.server, right.guild);
		});

	context->result->snapshot.guilds = std::move(guilds);
	context->result->snapshot.has_guilds = true;
	context->guilds = true;
}

// ---------------------------------------------------------------------------
// InitItem.csv
// ---------------------------------------------------------------------------

void ConvertInitItems(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "InitItem.csv";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy init-item file is missing");
		return;
	}

	std::vector<InitItemEntry> items;

	for (const std::string &line : Lines(text))
	{
		std::string normalized = line;

		for (char &character : normalized)
		{
			if (character == ',')
				character = ' ';
		}

		const std::vector<std::string> tokens = Tokens(normalized);

		if (tokens.empty())
			continue;

		std::int64_t index = -1;
		std::int64_t x = 0;
		std::int64_t y = 0;
		std::int64_t rotate = 0;

		const bool parsed = tokens.size() >= 4
			&& ParseInt(tokens[0], &index) && ParseInt(tokens[1], &x)
			&& ParseInt(tokens[2], &y) && ParseInt(tokens[3], &rotate);

		if (!parsed)
		{
			Add(context->result, file, line, "rejected",
				"expected index,posx,posy,rotate");
			continue;
		}

		if (index == -1)
			continue;

		if (index < 0 || index > kMaxItemIndex)
		{
			Add(context->result, file, line, "rejected",
				"item index is outside 0-" + std::to_string(kMaxItemIndex));
			continue;
		}

		if (x < 0 || x > 32767 || y < 0 || y > 32767 || rotate < 0
			|| rotate > 3)
		{
			Add(context->result, file, line, "rejected",
				"position or rotation is outside the supported range");
			continue;
		}

		if (items.size() >= static_cast<std::size_t>(kMaxInitItems))
		{
			Add(context->result, file, line, "rejected",
				"more than " + std::to_string(kMaxInitItems)
					+ " initial items");
			continue;
		}

		InitItemEntry entry;
		entry.ordinal = static_cast<std::int32_t>(items.size());
		entry.index = static_cast<std::int32_t>(index);
		entry.x = static_cast<std::int32_t>(x);
		entry.y = static_cast<std::int32_t>(y);
		entry.rotate = static_cast<std::int32_t>(rotate);
		items.push_back(entry);
		Add(context->result, file, line, "mapped",
			"ordinal " + std::to_string(entry.ordinal));
	}

	context->result->snapshot.init_items = std::move(items);
	context->result->snapshot.has_init_items = true;
	context->init_items = true;
}

// ---------------------------------------------------------------------------
// SancRate.txt, QuestsRate.txt, CompRate.txt
// ---------------------------------------------------------------------------

void ConvertSancRate(const std::string &sourceRoot, ConvertContext *context,
	RatesData *rates, std::set<std::string> *seen)
{
	const std::string file = "Settings/SancRate.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy sanctification rate file is missing");
		return;
	}

	for (const std::string &line : Lines(text))
	{
		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		const std::string key = Upper(tokens[0]);
		const bool poGrade = key.rfind("PO_", 0) == 0 && key.size() == 4;
		const bool plGrade = key.rfind("PL_", 0) == 0 && key.size() == 4;

		if (poGrade || plGrade)
		{
			std::int64_t grade = 0;
			const char slot = key[3];

			if (tokens.size() < 2 || !ParseInt(tokens[1], &grade)
				|| slot < 'A' || slot > 'E' || grade < 0 || grade > 9)
			{
				Add(context->result, file, line, "rejected",
					"grade slot A-E and value 0-9 are required");
				continue;
			}

			if (poGrade)
			{
				rates->po_grade[slot - 'A'] = static_cast<std::int32_t>(grade);
				seen->insert("sanctification.po_grade");
			}
			else
			{
				rates->pl_grade[slot - 'A'] = static_cast<std::int32_t>(grade);
				seen->insert("sanctification.pl_grade");
			}

			Add(context->result, file, line, "mapped", "grade");
			continue;
		}

		std::int64_t index = 0;
		std::int64_t value = 0;

		if (tokens.size() < 3 || !ParseInt(tokens[1], &index)
			|| !ParseInt(tokens[2], &value))
		{
			Add(context->result, file, line, "rejected",
				"expected keyword index value");
			continue;
		}

		if (key == "PO" || (key.size() >= 4
			&& key.compare(key.size() - 4, 4, "MAGO") == 0))
		{
			if (index < 0 || index >= kSancSlots || value < 0 || value > 100)
			{
				Add(context->result, file, line, "rejected",
					"index 0-11 and value 0-100 are required");
				continue;
			}

			rates->po[static_cast<std::size_t>(index)] = static_cast<std::int32_t>(value);
			seen->insert("sanctification.po");
			Add(context->result, file, line, "mapped", "po rate");
			continue;
		}

		if (key == "PL")
		{
			if (index < 0 || index >= kSancSlots || value < 0 || value > 100)
			{
				Add(context->result, file, line, "rejected",
					"index 0-11 and value 0-100 are required");
				continue;
			}

			rates->pl[static_cast<std::size_t>(index)] = static_cast<std::int32_t>(value);
			seen->insert("sanctification.pl");
			Add(context->result, file, line, "mapped", "pl rate");
			continue;
		}

		Add(context->result, file, line, "rejected", "unknown rate keyword");
	}
}

void ConvertQuestsRate(const std::string &sourceRoot, ConvertContext *context,
	RatesData *rates, std::set<std::string> *seen)
{
	const std::string file = "Settings/QuestsRate.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy quest rate file is missing");
		return;
	}

	for (const std::string &line : Lines(text))
	{
		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		const std::string key = Upper(tokens[0]);
		std::int64_t index = 0;

		if (key == "EXP")
		{
			std::int64_t first = 0;
			std::int64_t second = 0;

			if (tokens.size() < 4 || !ParseInt(tokens[1], &index)
				|| !ParseInt(tokens[2], &first)
				|| !ParseInt(tokens[3], &second) || index < 0
				|| index >= kQuestRanks || first < 0 || first >= 2000000000
				|| second < 0 || second >= 2000000000)
			{
				Add(context->result, file, line, "rejected",
					"EXP requires rank 0-4 and two values in 0-1999999999");
				continue;
			}

			rates->exp[static_cast<std::size_t>(index)][0] = static_cast<std::int32_t>(first);
			rates->exp[static_cast<std::size_t>(index)][1] = static_cast<std::int32_t>(second);
			seen->insert("quests.exp");
			Add(context->result, file, line, "mapped", "exp");
			continue;
		}

		if (key == "COIN")
		{
			std::int64_t value = 0;

			if (tokens.size() < 3 || !ParseInt(tokens[1], &index)
				|| !ParseInt(tokens[2], &value) || index < 0
				|| index >= kQuestRanks || value < 0 || value > 2000000000)
			{
				Add(context->result, file, line, "rejected",
					"COIN requires rank 0-4 and a value in 0-2000000000");
				continue;
			}

			rates->coin[static_cast<std::size_t>(index)] = static_cast<std::int32_t>(value);
			seen->insert("quests.coin");
			Add(context->result, file, line, "mapped", "coin");
			continue;
		}

		if (key == "LEVEL")
		{
			std::int64_t values[4] = {};

			if (tokens.size() < 6 || !ParseInt(tokens[1], &index))
			{
				Add(context->result, file, line, "rejected",
					"LEVEL requires rank 0-4 and four levels");
				continue;
			}

			bool valid = index >= 0 && index < kQuestRanks;

			for (int i = 0; i < 4 && valid; ++i)
			{
				if (!ParseInt(tokens[2 + i], &values[i]) || values[i] < 0
					|| values[i] > kMaxLevel)
					valid = false;
			}

			if (!valid)
			{
				Add(context->result, file, line, "rejected",
					"LEVEL requires rank 0-4 and four values in 0-"
						+ std::to_string(kMaxLevel));
				continue;
			}

			for (int i = 0; i < 4; ++i)
				rates->level[static_cast<std::size_t>(index)][static_cast<std::size_t>(i)] = static_cast<std::int32_t>(values[i]);

			seen->insert("quests.level");
			Add(context->result, file, line, "mapped", "level window");
			continue;
		}

		Add(context->result, file, line, "rejected", "unknown rate keyword");
	}
}

void ConvertCompRate(const std::string &sourceRoot, ConvertContext *context,
	RatesData *rates, std::set<std::string> *seen)
{
	const std::string file = "Settings/CompRate.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy composition rate file is missing");
		return;
	}

	for (const std::string &line : Lines(text))
	{
		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		const std::string key = Upper(tokens[0]);

		std::int64_t value = 0;

		if (tokens.size() < 3 || !ParseInt(tokens[2], &value) || value < 0
			|| value > 100)
		{
			Add(context->result, file, line, "rejected",
				"expected keyword name value with value in 0-100");
			continue;
		}

		const std::string &name = tokens[1];

		if (key == "EHRE")
		{
			int slot = -1;

			if (name == "PACOTE_ORI")
				slot = 1;
			else if (name == "MISTERIOSA")
				slot = 2;
			else if (name == "ESPIRITUAL")
				slot = 3;
			else if (name == "AMUNRA")
				slot = 4;
			else if (name == "TRAJE_MONTARIA")
				slot = 6;
			else if (name == "RETIRAR_TRAJE_MONTARIA")
				slot = 7;
			else if (name == "SOUL")
				slot = 8;

			if (slot < 0)
			{
				Add(context->result, file, line, "rejected",
					"unknown EHRE field");
				continue;
			}

			rates->ehre[slot] = static_cast<std::int32_t>(value);
			seen->insert("composition.ehre");
			Add(context->result, file, line, "mapped", "ehre");
			continue;
		}

		if (key == "TINY" && name == "CHANCEBASE")
		{
			rates->tiny_base = static_cast<std::int32_t>(value);
			seen->insert("composition.tiny_base");
			Add(context->result, file, line, "mapped", "tiny base");
			continue;
		}

		if (key == "SHANY" && name == "CHANCEBASE")
		{
			rates->shany_base = static_cast<std::int32_t>(value);
			seen->insert("composition.shany_base");
			Add(context->result, file, line, "mapped", "shany base");
			continue;
		}

		if (key == "AILYN" && name == "CHANCEBASE")
		{
			rates->ailyn_base = static_cast<std::int32_t>(value);
			seen->insert("composition.ailyn_base");
			Add(context->result, file, line, "mapped", "ailyn base");
			continue;
		}

		if (key == "AGATHA" && name == "CHANCEBASE")
		{
			rates->agatha_base = static_cast<std::int32_t>(value);
			seen->insert("composition.agatha_base");
			Add(context->result, file, line, "mapped", "agatha base");
			continue;
		}

		if (key == "ODIN")
		{
			int slot = -1;

			if (name == "ITEM_CELESTIAL")
				slot = 1;
			else if (name == "PISTA")
				slot = 3;
			else if (name == "DESTRAVE_LV40")
				slot = 4;
			else if (name == "PEDRA_DA_FURIA")
				slot = 5;
			else if (name == "SECRETA_AGUA")
				slot = 6;
			else if (name == "SECRETA_TERRA")
				slot = 7;
			else if (name == "SECRETA_SOL")
				slot = 8;
			else if (name == "SECRETA_VENTO")
				slot = 9;
			else if (name == "SEMENTE_CRISTAL")
				slot = 10;
			else if (name == "CAPA_CELESTIAL")
				slot = 11;
			else if (name.rfind("ITEM_12_SECRETA", 0) == 0)
			{
				rates->item_sanc[0] = static_cast<std::int32_t>(value);
				seen->insert("composition.item_sanc");
				Add(context->result, file, line, "mapped", "item sanc");
				continue;
			}
			else if (name.rfind("ITEM_12_REF_", 0) == 0)
			{
				const std::string suffix = name.substr(12);

				if (suffix.empty() || suffix.size() > 1 || suffix[0] < '0'
					|| suffix[0] > '9')
				{
					Add(context->result, file, line, "rejected",
						"unknown ODIN reference field");
					continue;
				}

				rates->item_sanc[1 + (suffix[0] - '0')]
					= static_cast<std::int32_t>(value);
				seen->insert("composition.item_sanc");
				Add(context->result, file, line, "mapped", "item sanc");
				continue;
			}
			else if (name.rfind("ITEM_12_MINUS_", 0) == 0)
			{
				const std::string suffix = name.substr(14);
				std::int64_t minus = 0;

				if (!ParseInt(suffix, &minus) || minus < 12 || minus > 15)
				{
					Add(context->result, file, line, "rejected",
						"unknown ODIN minus field");
					continue;
				}

				rates->item_sanc_minus[static_cast<std::size_t>(minus - 12)]
					= static_cast<std::int32_t>(value);
				seen->insert("composition.item_sanc_minus");
				Add(context->result, file, line, "mapped", "item sanc minus");
				continue;
			}

			if (slot < 0)
			{
				Add(context->result, file, line, "rejected",
					"unknown ODIN field");
				continue;
			}

			rates->odin[slot] = static_cast<std::int32_t>(value);
			seen->insert("composition.odin");
			Add(context->result, file, line, "mapped", "odin");
			continue;
		}

		if (key == "COMPOSITOR")
		{
			int slot = -1;

			if (name == "ITEM_+7")
				slot = 0;
			else if (name == "ITEM_+8")
				slot = 1;
			else if (name == "ITEM_+9")
				slot = 2;

			if (slot < 0)
			{
				Add(context->result, file, line, "rejected",
					"unknown COMPOSITOR field");
				continue;
			}

			rates->anvil_chance[slot] = static_cast<std::int32_t>(value);
			seen->insert("composition.anvil_chance");
			Add(context->result, file, line, "mapped", "anvil chance");
			continue;
		}

		Add(context->result, file, line, "rejected", "unknown rate keyword");
	}
}

void ConvertRates(const std::string &sourceRoot, ConvertContext *context)
{
	RatesData rates = DefaultRates();
	std::set<std::string> seen;

	ConvertSancRate(sourceRoot, context, &rates, &seen);
	ConvertQuestsRate(sourceRoot, context, &rates, &seen);
	ConvertCompRate(sourceRoot, context, &rates, &seen);

	const struct
	{
		const char *field;
		const char *group;
	} fields[] =
	{
		{ "sanctification.po", "sanctification" },
		{ "sanctification.pl", "sanctification" },
		{ "sanctification.po_grade", "sanctification" },
		{ "sanctification.pl_grade", "sanctification" },
		{ "quests.exp", "quests" },
		{ "quests.coin", "quests" },
		{ "quests.level", "quests" },
		{ "composition.ehre", "composition" },
		{ "composition.odin", "composition" },
		{ "composition.item_sanc", "composition" },
		{ "composition.item_sanc_minus", "composition" },
		{ "composition.anvil_chance", "composition" },
		{ "composition.tiny_base", "composition" },
		{ "composition.shany_base", "composition" },
		{ "composition.ailyn_base", "composition" },
		{ "composition.agatha_base", "composition" }
	};

	for (const auto &field : fields)
	{
		if (seen.count(field.field) == 0)
		{
			Add(context->result, "Settings", field.field, "defaulted",
				"not present in the legacy tree; compiled default used");
		}
	}

	context->result->snapshot.rates = rates;
	context->result->snapshot.has_rates = true;
	context->rates = true;
}

// ---------------------------------------------------------------------------
// LevelItem.txt
// ---------------------------------------------------------------------------

void ConvertLevelItems(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "LevelItem.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy level-item file is missing");
		return;
	}

	std::vector<LevelItemEntry> items;

	for (const std::string &line : Lines(text))
	{
		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		std::int64_t values[10] = {};

		if (tokens.size() < 10)
		{
			Add(context->result, file, line, "rejected",
				"expected class build level index and six effect values");
			continue;
		}

		bool valid = true;

		for (int i = 0; i < 10 && valid; ++i)
		{
			if (!ParseInt(tokens[i], &values[i]))
				valid = false;
		}

		if (!valid || values[0] < 0 || values[0] > kLevelClasses
			|| values[1] < 0 || values[1] > kLevelBuilds || values[2] < 0
			|| values[2] > kMaxLevel || values[3] < 0
			|| values[3] > kMaxItemIndex)
		{
			Add(context->result, file, line, "rejected",
				"class/build/level/item is outside the supported range");
			continue;
		}

		for (int i = 4; i < 10; ++i)
		{
			if (values[i] < 0 || values[i] > 255)
				valid = false;
		}

		if (!valid)
		{
			Add(context->result, file, line, "rejected",
				"effect and value must be in 0-255");
			continue;
		}

		LevelItemEntry entry;
		entry.cls = static_cast<std::int32_t>(values[0]);
		entry.build = static_cast<std::int32_t>(values[1]);
		entry.level = static_cast<std::int32_t>(values[2]);
		entry.item.index = static_cast<std::int32_t>(values[3]);

		for (int i = 0; i < kItemEffects; ++i)
		{
			entry.item.effects[i].effect = static_cast<std::int32_t>(
				values[4 + i * 2]);
			entry.item.effects[i].value = static_cast<std::int32_t>(
				values[5 + i * 2]);
		}

		auto found = std::find_if(items.begin(), items.end(),
			[&entry](const LevelItemEntry &existing)
			{
				return existing.cls == entry.cls
					&& existing.build == entry.build
					&& existing.level == entry.level;
			});

		if (found != items.end())
		{
			*found = entry;
			Add(context->result, file, line, "defaulted",
				"duplicate level item resolved to the last line");
		}
		else
		{
			items.push_back(entry);
			Add(context->result, file, line, "mapped",
				"class " + std::to_string(entry.cls) + " build "
					+ std::to_string(entry.build) + " level "
					+ std::to_string(entry.level));
		}
	}

	std::sort(items.begin(), items.end(),
		[](const LevelItemEntry &left, const LevelItemEntry &right)
		{
			return std::tie(left.cls, left.build, left.level)
				< std::tie(right.cls, right.build, right.level);
		});

	context->result->snapshot.level_items = std::move(items);
	context->result->snapshot.has_level_items = true;
	context->level_items = true;
}

// ---------------------------------------------------------------------------
// Settings/CastleQuest.txt
// ---------------------------------------------------------------------------

bool ParseCastlePrize(const std::vector<std::string> &tokens,
	CastleQuestEntry *entry)
{
	if (tokens.size() < 8)
		return false;

	std::int64_t values[7] = {};

	if (!ParseInt(tokens[1], &values[0]) || values[0] < 0
		|| values[0] > kMaxItemIndex)
		return false;

	for (int i = 1; i < 7; ++i)
	{
		if (!ParseInt(tokens[1 + i], &values[i]) || values[i] < 0
			|| values[i] > 255)
			return false;
	}

	std::string slotText = tokens[0].substr(6);

	if (!slotText.empty() && slotText.back() == ':')
		slotText.pop_back();

	std::int64_t slot = 0;

	if (!ParseInt(slotText, &slot) || slot < 0 || slot >= kMaxPrizeSlots)
		return false;

	CastlePrize prize;
	prize.slot = static_cast<std::int32_t>(slot);
	prize.item.index = static_cast<std::int32_t>(values[0]);

	for (int i = 0; i < kItemEffects; ++i)
	{
		prize.item.effects[i].effect = static_cast<std::int32_t>(
			values[1 + i * 2]);
		prize.item.effects[i].value = static_cast<std::int32_t>(
			values[2 + i * 2]);
	}

	for (CastlePrize &existing : entry->prizes)
	{
		if (existing.slot == prize.slot)
		{
			existing = prize;
			return true;
		}
	}

	entry->prizes.push_back(prize);
	return true;
}

void ConvertCastleQuests(const std::string &sourceRoot,
	ConvertContext *context)
{
	const std::string file = "Settings/CastleQuest.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy castle-quest file is missing");
		return;
	}

	std::vector<CastleQuestEntry> quests;
	CastleQuestEntry current;
	bool inSection = false;

	auto flush = [&]()
	{
		if (!inSection)
			return;

		std::sort(current.prizes.begin(), current.prizes.end(),
			[](const CastlePrize &left, const CastlePrize &right)
			{
				return left.slot < right.slot;
			});
		quests.push_back(current);
		inSection = false;
	};

	for (const std::string &line : Lines(text))
	{
		if (line.empty() || line[0] == '/')
			continue;

		if (line[0] == '#')
		{
			flush();

			if (quests.size() >= static_cast<std::size_t>(kMaxCastleQuests))
			{
				Add(context->result, file, line, "rejected",
					"more than " + std::to_string(kMaxCastleQuests)
						+ " castle quests");
				continue;
			}

			current = CastleQuestEntry();
			current.id = static_cast<std::int32_t>(quests.size());
			inSection = true;
			Add(context->result, file, "quest " + std::to_string(current.id),
				"mapped", "section");
			continue;
		}

		if (!inSection)
		{
			Add(context->result, file, line, "rejected",
				"entry appears before the first section marker");
			continue;
		}

		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		const std::string key = Upper(tokens[0]);

		if (key.rfind("PRIZE_", 0) == 0)
		{
			if (!ParseCastlePrize(tokens, &current))
			{
				Add(context->result, file, line, "rejected",
					"prize requires slot 0-63 and index plus six effect values");
				continue;
			}

			Add(context->result, file, line, "mapped", "prize");
			continue;
		}

		if (key == "PARTYPRIZE:")
		{
			if (tokens.size() < 2)
			{
				Add(context->result, file, line, "rejected",
					"PARTYPRIZE requires ON or OFF");
				continue;
			}

			current.party_prize = Upper(tokens[1]) == "ON";
			Add(context->result, file, line, "mapped", key);
			continue;
		}

		std::int64_t value = 0;

		if (tokens.size() < 2 || !ParseInt(tokens[1], &value))
		{
			Add(context->result, file, line, "rejected",
				"expected keyword value");
			continue;
		}

		if (key == "MOB_INITIAL:")
		{
			if (value < 0 || value > kMaxMobIndex)
			{
				Add(context->result, file, line, "rejected",
					"mob index is outside the supported range");
				continue;
			}

			current.mob_initial = static_cast<std::int32_t>(value);
		}
		else if (key == "MOB_END:")
		{
			if (value < 0 || value > kMaxMobIndex)
			{
				Add(context->result, file, line, "rejected",
					"mob index is outside the supported range");
				continue;
			}

			current.mob_end = static_cast<std::int32_t>(value);
		}
		else if (key == "BOSS1:" || key == "BOSS2:")
		{
			if (value < 0 || value > kMaxMobIndex)
			{
				Add(context->result, file, line, "rejected",
					"mob index is outside the supported range");
				continue;
			}

			current.boss[key == "BOSS1:" ? 0 : 1]
				= static_cast<std::int32_t>(value);
		}
		else if (key == "COINPRIZE:")
		{
			if (value < 0 || value > 2000000000)
			{
				Add(context->result, file, line, "rejected",
					"coin prize is outside 0-2000000000");
				continue;
			}

			current.coin_prize = static_cast<std::int32_t>(value);
		}
		else if (key == "EXPPRIZE_ARCH:")
		{
			current.exp_prize[1] = static_cast<std::int32_t>(value);
		}
		else if (key == "EXPPRIZE_MORTAL:")
		{
			current.exp_prize[2] = static_cast<std::int32_t>(value);
		}
		else if (key == "EXPPRIZE_CELESTIAL:")
		{
			current.exp_prize[3] = static_cast<std::int32_t>(value);
			current.exp_prize[4] = static_cast<std::int32_t>(value);
		}
		else if (key == "EXPPRIZE_SUBCELESTIAL:")
		{
			current.exp_prize[2] = static_cast<std::int32_t>(value);
		}
		else if (key == "QUESTTIME:")
		{
			if (value < 0 || value > 1000000)
			{
				Add(context->result, file, line, "rejected",
					"quest time is outside 0-1000000");
				continue;
			}

			current.quest_time = static_cast<std::int32_t>(value);
		}
		else
		{
			Add(context->result, file, line, "rejected",
				"unknown castle quest keyword");
			continue;
		}

		Add(context->result, file, line, "mapped", key);
	}

	flush();

	std::sort(quests.begin(), quests.end(),
		[](const CastleQuestEntry &left, const CastleQuestEntry &right)
		{
			return left.id < right.id;
		});

	context->result->snapshot.castle_quests = std::move(quests);
	context->result->snapshot.has_castle_quests = true;
	context->castle_quests = true;
}

// ---------------------------------------------------------------------------
// itemlist.csv and extraitem.csv
// ---------------------------------------------------------------------------

// Legacy item files use a few aliases that the effects header does not always
// declare. The working client table stores the canonical id, so resolve the
// alias only when the header has no exact definition.
std::string CanonicalEffectName(const std::string &name)
{
	static const struct
	{
		const char *alias;
		const char *canonical;
	} kAliases[] =
	{
		{ "EF_MONTH", "EF_WDAY" },
		{ "EF_MINUTE", "EF_MIN" }
	};

	for (const auto &entry : kAliases)
	{
		if (name == entry.alias)
			return entry.canonical;
	}

	return name;
}

std::vector<std::int64_t> SplitDotted(const std::string &text)
{
	std::vector<std::int64_t> values;
	std::size_t start = 0;

	while (start <= text.size())
	{
		const std::size_t end = text.find('.', start);
		const std::string part = text.substr(start,
			end == std::string::npos ? std::string::npos : end - start);
		std::int64_t value = 0;

		if (!part.empty())
			ParseInt(part, &value);

		values.push_back(value);

		if (end == std::string::npos)
			break;

		start = end + 1;
	}

	return values;
}

void ConvertItemFile(const std::string &sourceRoot, const std::string &file,
	bool required, ConvertContext *context, const std::string &firstSource,
	std::vector<ItemEntry> *items, std::map<std::int32_t, std::size_t> *positions)
{
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(),
			required ? "rejected" : "defaulted",
			required ? "legacy item file is missing"
				: "legacy item file is absent; no rows added");
		return;
	}

	std::map<std::string, std::int32_t> effectIds;

	for (const EffectEntry &effect : context->result->snapshot.effects)
		effectIds[effect.name] = effect.id;

	for (const std::string &line : Lines(text))
	{
		std::string normalized = line;

		for (char &character : normalized)
		{
			if (character == ',')
				character = ' ';
		}

		const std::vector<std::string> tokens = Tokens(normalized);

		if (tokens.empty())
			continue;

		std::int64_t index = -1;

		if (tokens.size() < 9 || !ParseInt(tokens[0], &index))
		{
			Add(context->result, file, line, "rejected",
				"expected index, name, mesh.texture, requirements and five "
				"scalar fields");
			continue;
		}

		if (index == -1)
			continue;

		if (index < 0 || index > kMaxItemIndex)
		{
			Add(context->result, file, line, "rejected",
				"item index is outside 0-" + std::to_string(kMaxItemIndex));
			continue;
		}

		const std::string &name = tokens[1];

		if (name.empty()
			|| static_cast<std::int32_t>(name.size()) >= kItemNameLength)
		{
			Add(context->result, file, line, "rejected",
				"item name must be 1-" + std::to_string(kItemNameLength - 1)
					+ " bytes");
			continue;
		}

		const std::vector<std::int64_t> meshTexture = SplitDotted(tokens[2]);

		if (meshTexture.empty() || meshTexture[0] < -32768
			|| meshTexture[0] > 32767
			|| (meshTexture.size() > 1
				&& (meshTexture[1] < -32768 || meshTexture[1] > 32767)))
		{
			Add(context->result, file, line, "rejected",
				"mesh and texture must be in -32768-32767");
			continue;
		}

		const std::vector<std::int64_t> requirements = SplitDotted(tokens[3]);

		if (requirements.size() > static_cast<std::size_t>(kItemRequirements))
		{
			Add(context->result, file, line, "rejected",
				"requirements must have at most five values");
			continue;
		}

		ItemEntry entry;
		entry.index = static_cast<std::int32_t>(index);
		entry.name = name;
		// A negative mesh marks a skill book; the texture slot carries the
		// SkillData.csv index (for example -1.26 is mesh -1, skill 26).
		entry.mesh = static_cast<std::int32_t>(meshTexture[0]);
		entry.texture = meshTexture.size() > 1
			? static_cast<std::int32_t>(meshTexture[1]) : 0;

		bool requirementsValid = true;

		for (std::size_t i = 0; i < requirements.size(); ++i)
		{
			if (requirements[i] < -32768 || requirements[i] > 32767)
			{
				requirementsValid = false;
				break;
			}

			entry.req[i] = static_cast<std::int32_t>(requirements[i]);
		}

		if (!requirementsValid)
		{
			Add(context->result, file, line, "rejected",
				"requirements must be in -32768-32767");
			continue;
		}

		std::int64_t scalars[5] = {};
		bool scalarsValid = true;

		for (int i = 0; i < 5; ++i)
		{
			if (!ParseInt(tokens[4 + i], &scalars[i])
				|| scalars[i] < (i == 1 ? 0 : -32768)
				|| scalars[i] > (i == 1 ? 2000000000 : 32767))
			{
				scalarsValid = false;
				break;
			}
		}

		if (!scalarsValid)
		{
			Add(context->result, file, line, "rejected",
				"unique, price, pos, extra and grade are outside the "
				"supported ranges (price 0-2000000000, other fields "
				"-32768-32767)");
			continue;
		}

		entry.unique = static_cast<std::int32_t>(scalars[0]);
		entry.price = static_cast<std::int32_t>(scalars[1]);
		entry.pos = static_cast<std::int32_t>(scalars[2]);
		entry.extra = static_cast<std::int32_t>(scalars[3]);
		entry.grade = static_cast<std::int32_t>(scalars[4]);

		bool rejected = false;
		std::size_t slot = 0;

		for (std::size_t i = 9; i + 1 < tokens.size()
			&& slot < static_cast<std::size_t>(kMaxStaticEffects); i += 2)
		{
			const std::string &effectName = tokens[i];

			if (effectName.empty() || effectName == "0"
				|| effectName == "-" || effectName == "NONE")
				continue;

			std::int64_t value = 0;

			if (!ParseInt(tokens[i + 1], &value) || value < 0
				|| value > 32767)
			{
				Add(context->result, file, line, "rejected",
					"effect value must be in 0-32767");
				rejected = true;
				break;
			}

			auto found = effectIds.find(effectName);

			if (found == effectIds.end())
				found = effectIds.find(CanonicalEffectName(effectName));

			if (found == effectIds.end())
			{
				Add(context->result, file, line, "rejected",
					"unknown effect name \"" + effectName + "\"");
				rejected = true;
				break;
			}

			entry.effects[slot].effect = found->second;
			entry.effects[slot].value = static_cast<std::int32_t>(value);
			++slot;
		}

		if (rejected)
			continue;

		const auto existing = positions->find(entry.index);

		if (existing != positions->end())
		{
			(*items)[existing->second] = entry;
			Add(context->result, file, line, "defaulted",
				"index " + std::to_string(entry.index) + " overrides "
					+ firstSource);
		}
		else
		{
			(*positions)[entry.index] = items->size();
			items->push_back(entry);
			Add(context->result, file, line, "mapped",
				"item " + std::to_string(entry.index));
		}
	}
}

void ConvertItems(const std::string &sourceRoot, ConvertContext *context)
{
	std::vector<ItemEntry> items;
	std::map<std::int32_t, std::size_t> positions;

	ConvertItemFile(sourceRoot, "itemlist.csv", true, context, "itemlist.csv",
		&items, &positions);
	ConvertItemFile(sourceRoot, "extraitem.csv", false, context,
		"itemlist.csv", &items, &positions);

	std::sort(items.begin(), items.end(),
		[](const ItemEntry &left, const ItemEntry &right)
		{
			return left.index < right.index;
		});

	context->result->snapshot.items = std::move(items);
	context->result->snapshot.has_items = true;
	context->items = true;
}

// ---------------------------------------------------------------------------
// SkillData.csv
// ---------------------------------------------------------------------------

void ConvertSkills(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "SkillData.csv";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "rejected",
			"legacy skill file is missing");
		return;
	}

	std::vector<SkillEntry> skills;
	std::set<std::int32_t> indices;

	for (const std::string &line : Lines(text))
	{
		std::string normalized = line;

		for (char &character : normalized)
		{
			if (character == ',')
				character = ' ';
		}

		const std::vector<std::string> tokens = Tokens(normalized);

		if (tokens.empty())
			continue;

		if (!tokens[0].empty()
			&& (tokens[0][0] == '#' || tokens[0][0] == ';'))
			continue;

		std::int64_t index = -1;

		if (tokens.size() < 22 || !ParseInt(tokens[0], &index))
		{
			Add(context->result, file, line, "rejected",
				"expected 22 skill fields");
			continue;
		}

		if (index < 0 || index > kMaxSkillIndex)
		{
			Add(context->result, file, line, "rejected",
				"skill index is outside 0-" + std::to_string(kMaxSkillIndex));
			continue;
		}

		if (!indices.insert(static_cast<std::int32_t>(index)).second)
		{
			Add(context->result, file, line, "rejected",
				"duplicate skill index " + std::to_string(index));
			continue;
		}

		SkillEntry entry;
		entry.index = static_cast<std::int32_t>(index);

		std::int64_t values[12] = {};
		bool valid = true;

		for (int i = 0; i < 12; ++i)
		{
			if (!ParseInt(tokens[1 + i], &values[i]) || values[i] < 0
				|| values[i] > 2000000000)
				valid = false;
		}

		if (!valid)
		{
			Add(context->result, file, line, "rejected",
				"skill numeric fields must be in 0-2000000000");
			continue;
		}

		entry.skill_point = static_cast<std::int32_t>(values[0]);
		entry.target_type = static_cast<std::int32_t>(values[1]);
		entry.mana = static_cast<std::int32_t>(values[2]);
		entry.delay = static_cast<std::int32_t>(values[3]);
		entry.range = static_cast<std::int32_t>(values[4]);
		entry.instance_type = static_cast<std::int32_t>(values[5]);
		entry.instance_value = static_cast<std::int32_t>(values[6]);
		entry.tick_type = static_cast<std::int32_t>(values[7]);
		entry.tick_value = static_cast<std::int32_t>(values[8]);
		entry.affect_type = static_cast<std::int32_t>(values[9]);
		entry.affect_value = static_cast<std::int32_t>(values[10]);
		entry.affect_time = static_cast<std::int32_t>(values[11] / 4);

		// The legacy reader scans two action tokens into the same buffer, so
		// the second token is the effective one.
		const std::vector<std::int64_t> action = SplitDotted(tokens[14]);

		for (std::size_t i = 0; i < action.size()
			&& i < static_cast<std::size_t>(kSkillActions); ++i)
		{
			if (action[i] < 0 || action[i] > 255)
			{
				Add(context->result, file, line, "rejected",
					"action values must be in 0-255");
				valid = false;
				break;
			}

			entry.action[i] = static_cast<std::int32_t>(action[i]);
		}

		if (!valid)
			continue;

		std::int64_t tail[7] = {};

		for (int i = 0; i < 7; ++i)
		{
			if (!ParseInt(tokens[15 + i], &tail[i]) || tail[i] < 0
				|| tail[i] > 2000000000)
			{
				Add(context->result, file, line, "rejected",
					"skill numeric fields must be in 0-2000000000");
				valid = false;
				break;
			}
		}

		if (!valid)
			continue;

		entry.instance_attribute = static_cast<std::int32_t>(tail[0]);
		entry.tick_attribute = static_cast<std::int32_t>(tail[1]);
		entry.aggressive = static_cast<std::int32_t>(tail[2]);
		entry.max_target = static_cast<std::int32_t>(tail[3]);
		entry.party = static_cast<std::int32_t>(tail[4]);
		entry.affect_resist = static_cast<std::int32_t>(tail[5]);
		entry.passive = static_cast<std::int32_t>(tail[6]);

		skills.push_back(entry);
		Add(context->result, file, line, "mapped",
			"skill " + std::to_string(entry.index));
	}

	std::sort(skills.begin(), skills.end(),
		[](const SkillEntry &left, const SkillEntry &right)
		{
			return left.index < right.index;
		});

	context->result->snapshot.skills = std::move(skills);
	context->result->snapshot.has_skills = true;
	context->skills = true;
}

// ---------------------------------------------------------------------------
// Language.txt and MobName.txt
// ---------------------------------------------------------------------------

void ConvertMessages(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "Language.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "defaulted",
			"legacy message file is absent; the pack has no messages");
		context->result->snapshot.has_messages = true;
		context->messages = true;
		return;
	}

	std::vector<MessageEntry> messages;
	std::set<std::int32_t> ids;

	for (const std::string &line : Lines(text))
	{
		if (line.empty())
			continue;

		// The legacy format is `<id>[ <macro>]<TAB><text>`: the reader scans
		// the leading integer and then uses the first tab as the text marker.
		std::size_t idStart = line.find_first_not_of(" \t");

		if (idStart == std::string::npos)
			continue;

		const std::size_t idEnd = line.find_first_of(" \t", idStart);
		const std::size_t tab = line.find('\t', idEnd);

		if (tab == std::string::npos)
		{
			Add(context->result, file, line, "rejected",
				"expected an index and a tab-separated text");
			continue;
		}

		std::int64_t id = 0;

		if (!ParseInt(line.substr(idStart, idEnd - idStart), &id) || id < 1
			|| id > kMaxMessageIndex)
		{
			Add(context->result, file, line, "rejected",
				"message id is outside 1-" + std::to_string(kMaxMessageIndex));
			continue;
		}

		std::string value = line.substr(tab + 1);

		if (!value.empty() && value.back() == '\r')
			value.pop_back();

		if (value.empty()
			|| static_cast<std::int32_t>(value.size()) >= kMessageLength)
		{
			Add(context->result, file, line, "rejected",
				"message text must be 1-" + std::to_string(kMessageLength - 1)
					+ " bytes");
			continue;
		}

		if (!ids.insert(static_cast<std::int32_t>(id)).second)
		{
			Add(context->result, file, line, "rejected",
				"duplicate message id " + std::to_string(id));
			continue;
		}

		MessageEntry entry;
		entry.id = static_cast<std::int32_t>(id);
		entry.text = value;
		messages.push_back(std::move(entry));
		Add(context->result, file, line, "mapped",
			"message " + std::to_string(id));
	}

	std::sort(messages.begin(), messages.end(),
		[](const MessageEntry &left, const MessageEntry &right)
		{
			return left.id < right.id;
		});

	context->result->snapshot.messages = std::move(messages);
	context->result->snapshot.has_messages = true;
	context->messages = true;
}

void ConvertMobNames(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "MobName.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "defaulted",
			"legacy mob-name file is absent; the pack has no mob names");
		context->result->snapshot.has_mob_names = true;
		context->mob_names = true;
		return;
	}

	std::vector<MobNameEntry> names;

	for (const std::string &line : Lines(text))
	{
		if (line.empty())
			continue;

		const std::size_t tab = line.find('\t');

		if (tab == std::string::npos)
		{
			Add(context->result, file, line, "rejected",
				"expected a name and a tab-separated display value");
			continue;
		}

		std::string name = line.substr(0, tab);
		std::string display = line.substr(tab + 1);

		if (!display.empty() && display.back() == '\r')
			display.pop_back();

		if (name.empty()
			|| static_cast<std::int32_t>(name.size()) >= kMobNameLength
			|| display.empty()
			|| static_cast<std::int32_t>(display.size()) >= kMobNameLength)
		{
			Add(context->result, file, line, "rejected",
				"mob name and display must be 1-"
					+ std::to_string(kMobNameLength - 1) + " bytes");
			continue;
		}

		if (names.size() >= static_cast<std::size_t>(kMaxMobNames))
		{
			Add(context->result, file, line, "rejected",
				"more than " + std::to_string(kMaxMobNames) + " mob names");
			continue;
		}

		MobNameEntry entry;
		entry.id = static_cast<std::int32_t>(names.size());
		entry.name = name;
		entry.display = display;
		names.push_back(std::move(entry));
		Add(context->result, file, line, "mapped",
			"mob name " + std::to_string(names.back().id));
	}

	context->result->snapshot.mob_names = std::move(names);
	context->result->snapshot.has_mob_names = true;
	context->mob_names = true;
}

// ---------------------------------------------------------------------------
// Mob, summon, base-mob and spawn files
// ---------------------------------------------------------------------------

// Mirrors CNPCSummon::Initialize; slots 40-49 stay empty.
const char *const kSummonOrder[kMaxSummonSlots] =
{
	"Condor", "Javali", "Lobo", "Urso", "Tigre", "Gorila", "Dragao_Negro",
	"Succubus", "Porco", "Javali_", "Porco", "Javali", "Lobo",
	"Dragao_menor", "Urso", "Dente_de_Sabre", "Sem_Sela_N", "Fantasma_N",
	"Leve_N", "Equip_N", "Andaluz_N", "Sem_Sela_B", "Fantasma_B", "Leve_B",
	"Equip_B", "Andaluz_B", "Fenrir", "Dragao", "FenrirSombra",
	"Tigre_de_Fogo", "Dragao_Vermelho", "Unicornio", "Pegasus", "Unisus",
	"Grifo", "Hipogrifo", "Grifo_Sangrento", "Svadilfire", "Sleipnir",
	"Pantera_Negra", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
	nullptr, nullptr, nullptr, nullptr
};

bool ReadBinaryFile(const std::string &path, std::string *bytes)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
		return false;

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	*bytes = buffer.str();
	return true;
}

bool ReadLegacyMob(const std::string &path, const std::string &name,
	MobSpec *spec, std::string *sizeError)
{
	std::string bytes;

	if (!ReadBinaryFile(path, &bytes))
	{
		*sizeError = "cannot read the mob record";
		return false;
	}

	return ReadLegacyMobSpec(bytes, name, spec, sizeError);
}

std::string MobFileOf(const std::string &directory, const std::string &name)
{
	return directory + "/" + name;
}

bool ValidMobFileName(const std::string &name)
{
	return !name.empty()
		&& static_cast<std::int32_t>(name.size()) < kMobNameLength;
}

struct ConvertedMob
{
	std::string bytes;
	MobSpec spec;
};

void SanitizeMobItems(MobSpec *spec, ConvertContext *context,
	const std::string &file, const std::string &record)
{
	if (spec->exp < 0)
	{
		Add(context->result, file, record, "defaulted",
			"experience " + std::to_string(spec->exp)
				+ " is negative and was cleared");
		spec->exp = 0;
	}

	const std::pair<const char *, std::vector<MobItem> *> lists[] =
	{
		{ "equip", &spec->equip },
		{ "carry", &spec->carry }
	};

	for (const auto &list : lists)
	{
		std::vector<MobItem> &items = *list.second;

		for (auto item = items.begin(); item != items.end();)
		{
			if (item->index >= 0 && item->index <= kMaxItemIndex)
			{
				++item;
				continue;
			}

			Add(context->result, file, record, "defaulted",
				std::string(list.first) + " slot " + std::to_string(item->slot)
					+ " item index " + std::to_string(item->index)
					+ " is outside the item table and was cleared");
			item = items.erase(item);
		}
	}
}

void ConvertMobDirectory(const std::string &sourceRoot, const char *dirname,
	const char *ns, std::map<std::string, ConvertedMob> *mobs,
	ConvertContext *context)
{
	const std::string root = ResolvePath(sourceRoot, dirname);
	std::error_code code;

	if (!std::filesystem::is_directory(root, code))
	{
		Add(context->result, dirname, std::string(), "defaulted",
			std::string("legacy ") + dirname + " directory is absent");
		return;
	}

	std::vector<std::string> names;

	for (const std::filesystem::directory_entry &entry :
		std::filesystem::directory_iterator(root, code))
	{
		if (code)
			break;

		if (!entry.is_regular_file())
			continue;

		names.push_back(entry.path().filename().string());
	}

	std::sort(names.begin(), names.end());

	for (const std::string &name : names)
	{
		const std::string file = MobFileOf(dirname, name);

		if (!ValidMobFileName(name))
		{
			Add(context->result, file, name, "rejected",
				"mob name is longer than "
					+ std::to_string(kMobNameLength - 1) + " bytes");
			continue;
		}

		const std::string path = ResolvePath(sourceRoot, file);
		std::string bytes;

		if (!ReadBinaryFile(path, &bytes))
		{
			Add(context->result, file, name, "rejected",
				"cannot read the mob record");
			continue;
		}

		ConvertedMob converted;
		converted.bytes = bytes;
		std::string parseError;

		if (!ReadLegacyMobSpec(bytes, name, &converted.spec, &parseError))
		{
			Add(context->result, file, name, "rejected", parseError);
			continue;
		}

		// ReadMob restores the preset name, so the effective MobName is the
		// key rather than the bytes stored in the file.
		converted.spec.mob_name = name;
		SanitizeMobItems(&converted.spec, context, file, name);

		auto existing = mobs->find(name);

		if (existing == mobs->end())
		{
			mobs->emplace(name, std::move(converted));
			Add(context->result, file, name, "mapped",
				std::string("mob ") + ns + "/" + name);
			continue;
		}

		if (existing->second.bytes == bytes)
		{
			Add(context->result, file, name, "defaulted",
				"identical duplicate of another directory was merged");
			continue;
		}

		Add(context->result, file, name, "rejected",
			"Boss/boss collision: the same name has different bytes in "
				"another directory");
	}
}

void ConvertMobs(const std::string &sourceRoot, ConvertContext *context)
{
	std::map<std::string, ConvertedMob> npc;
	std::map<std::string, ConvertedMob> boss;

	ConvertMobDirectory(sourceRoot, "npc", "npc", &npc, context);
	ConvertMobDirectory(sourceRoot, "Boss", "boss", &boss, context);
	ConvertMobDirectory(sourceRoot, "boss", "boss", &boss, context);

	std::vector<MobEntry> mobs;

	for (auto &entry : npc)
	{
		MobEntry parsed;
		parsed.ns = "npc";
		parsed.mob = std::move(entry.second.spec);
		mobs.push_back(std::move(parsed));
	}

	for (auto &entry : boss)
	{
		MobEntry parsed;
		parsed.ns = "boss";
		parsed.mob = std::move(entry.second.spec);
		mobs.push_back(std::move(parsed));
	}

	std::sort(mobs.begin(), mobs.end(),
		[](const MobEntry &left, const MobEntry &right)
		{
			return std::tie(left.ns, left.mob.name)
				< std::tie(right.ns, right.mob.name);
		});

	context->result->snapshot.mobs = std::move(mobs);
	context->result->snapshot.has_mobs = true;
	context->mobs = true;
}

void ConvertSummons(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "BaseSummon";

	if (!std::filesystem::is_directory(ResolvePath(sourceRoot, file)))
	{
		Add(context->result, file, std::string(), "defaulted",
			"legacy BaseSummon directory is absent; all slots stay empty");
		context->result->snapshot.has_summons = true;
		context->summons = true;
		return;
	}

	std::vector<SummonEntry> summons;

	for (std::int32_t slot = 0; slot < 40; ++slot)
	{
		const std::string name = kSummonOrder[slot];
		const std::string path = ResolvePath(sourceRoot,
			MobFileOf(file, name));
		std::string sizeError;
		SummonEntry entry;
		entry.slot = slot;

		if (!std::filesystem::exists(path))
		{
			Add(context->result, MobFileOf(file, name), name, "defaulted",
				"summon slot " + std::to_string(slot)
					+ " has no legacy record and stays empty");
			continue;
		}

		if (!ReadLegacyMob(path, name, &entry.mob, &sizeError))
		{
			Add(context->result, MobFileOf(file, name), name, "rejected",
				sizeError);
			continue;
		}

		entry.mob.mob_name = name;
		SanitizeMobItems(&entry.mob, context, MobFileOf(file, name), name);
		summons.push_back(std::move(entry));
		Add(context->result, MobFileOf(file, name), name, "mapped",
			"summon slot " + std::to_string(slot));
	}

	context->result->snapshot.summons = std::move(summons);
	context->result->snapshot.has_summons = true;
	context->summons = true;
}

void ConvertBaseMobs(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string dirname = "BaseMob";
	const std::string root = ResolvePath(sourceRoot, dirname);

	if (!std::filesystem::is_directory(root))
	{
		Add(context->result, dirname, std::string(), "defaulted",
			"legacy BaseMob directory is absent; the pack has no base mobs");
		return;
	}

	struct BaseFile
	{
		const char *name;
		std::int32_t cls;
	};

	const BaseFile files[] =
	{
		{ "TK", 0 },
		{ "FM", 1 },
		{ "BM", 2 },
		{ "HT", 3 }
	};

	std::vector<BaseMobEntry> baseMobs;

	for (const BaseFile &file : files)
	{
		const std::string relative = MobFileOf(dirname, file.name);
		std::string sizeError;
		BaseMobEntry entry;
		entry.cls = file.cls;

		if (!ReadLegacyMob(ResolvePath(sourceRoot, relative), std::string(),
				&entry.mob, &sizeError))
		{
			Add(context->result, relative, file.name, "rejected", sizeError);
			continue;
		}

		SanitizeMobItems(&entry.mob, context, relative, file.name);
		baseMobs.push_back(std::move(entry));
		Add(context->result, relative, file.name, "mapped",
			"base class " + std::to_string(file.cls));
	}

	context->result->snapshot.base_mobs = std::move(baseMobs);
	context->result->snapshot.has_base_mobs = true;
	context->base_mobs = true;
}

bool ParseSpawnInt(const std::vector<std::string> &tokens, std::int32_t *value)
{
	if (tokens.size() < 2)
		return false;

	std::int64_t parsed = 0;

	if (!ParseInt(tokens[1], &parsed))
		return false;

	*value = static_cast<std::int32_t>(parsed);
	return true;
}

std::string LowerAscii(const std::string &text)
{
	std::string out = text;

	for (char &character : out)
	{
		const unsigned char byte = static_cast<unsigned char>(character);

		if (byte >= 'A' && byte <= 'Z')
			character = static_cast<char>(byte - 'A' + 'a');
	}

	return out;
}

// Windows ignores trailing dots and spaces in file names, so a legacy
// NPCGener reference such as "Cap.Explor." resolves to "Cap.Explor". Map it to
// the exact pack key, which is what the runtime looks up.
std::string TrimReference(const std::string &text)
{
	std::size_t end = text.size();

	while (end > 0 && (text[end - 1] == '.' || text[end - 1] == ' '))
		--end;

	return text.substr(0, end);
}

std::string ResolveNpcName(const std::string &value,
	const Snapshot &snapshot)
{
	for (const MobEntry &mob : snapshot.mobs)
	{
		if (mob.ns == "npc" && mob.mob.name == value)
			return value;
	}

	const std::string needle = LowerAscii(TrimReference(value));

	for (const MobEntry &mob : snapshot.mobs)
	{
		if (mob.ns != "npc")
			continue;

		if (LowerAscii(TrimReference(mob.mob.name)) == needle)
			return mob.mob.name;
	}

	return value;
}

SpawnSegment &SpawnSegmentAt(SpawnEntry *spawn, std::size_t index)
{
	while (spawn->segments.size() <= index)
		spawn->segments.push_back(SpawnSegment());

	return spawn->segments[index];
}

void ConvertSpawns(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "NPCGener.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "defaulted",
			"legacy spawn file is absent; the pack has no spawns");
		context->result->snapshot.has_spawns = true;
		context->spawns = true;
		return;
	}

	std::vector<SpawnEntry> spawns;
	SpawnEntry current;
	bool active = false;

	for (const std::string &line : Lines(text))
	{
		if (line.empty())
			continue;

		if (line[0] == '/')
			continue;

		if (line[0] == '#')
		{
			if (active)
				spawns.push_back(current);

			current = SpawnEntry();
			current.index = static_cast<std::int32_t>(spawns.size());
			active = true;
			continue;
		}

		if (!active)
			continue;

		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.size() < 2)
			continue;

		std::string field = tokens[0];

		if (!field.empty() && field.back() == ':')
			field.pop_back();

		const std::string &value = tokens[1];

		if (field == "MinuteGenerate")
			ParseSpawnInt(tokens, &current.minute_generate);
		else if (field == "MaxNumMob")
			ParseSpawnInt(tokens, &current.max_mobs);
		else if (field == "MinGroup")
			ParseSpawnInt(tokens, &current.min_group);
		else if (field == "MaxGroup")
			ParseSpawnInt(tokens, &current.max_group);
		else if (field == "RouteType")
			ParseSpawnInt(tokens, &current.route_type);
		else if (field == "Formation")
			ParseSpawnInt(tokens, &current.formation);
		else if (field == "Leader")
		{
			if (value != "0")
			{
				current.leader = ResolveNpcName(value,
					context->result->snapshot);

				if (current.leader != value)
				{
					Add(context->result, file, line, "defaulted",
						"leader \"" + value + "\" resolved to \""
							+ current.leader + "\"");
				}

				if (static_cast<std::int32_t>(current.leader.size())
					>= kMobNameLength)
				{
					Add(context->result, file, line, "rejected",
						"leader name is longer than "
							+ std::to_string(kMobNameLength - 1) + " bytes");
				}
			}
		}
		else if (field == "Follower")
		{
			if (value != "0")
			{
				current.follower = ResolveNpcName(value,
					context->result->snapshot);

				if (current.follower != value)
				{
					Add(context->result, file, line, "defaulted",
						"follower \"" + value + "\" resolved to \""
							+ current.follower + "\"");
				}

				if (static_cast<std::int32_t>(current.follower.size())
					>= kMobNameLength)
				{
					Add(context->result, file, line, "rejected",
						"follower name is longer than "
							+ std::to_string(kMobNameLength - 1) + " bytes");
				}
			}
		}
		else if (field == "StartWait")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 0).wait);
		}
		else if (field == "StartRange")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 0).range);
		}
		else if (field == "StartX")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 0).x);
		}
		else if (field == "StartY")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 0).y);
		}
		else if (field == "DestWait")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 4).wait);
		}
		else if (field == "DestRange")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 4).range);
		}
		else if (field == "DestX")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 4).x);
		}
		else if (field == "DestY")
		{
			ParseSpawnInt(tokens, &SpawnSegmentAt(&current, 4).y);
		}
		else if (field.size() == 13 && field.compare(0, 8, "Segment") == 0)
		{
			// Segment<N>Range|X|Y|Wait
			const char digit = field[8];

			if (digit >= '1' && digit <= '3')
			{
				const std::size_t index = static_cast<std::size_t>(
					digit - '0');
				const std::string part = field.substr(9);

				if (part == "Range")
					ParseSpawnInt(tokens, &SpawnSegmentAt(&current,
						index).range);
				else if (part == "X")
					ParseSpawnInt(tokens, &SpawnSegmentAt(&current,
						index).x);
				else if (part == "Y")
					ParseSpawnInt(tokens, &SpawnSegmentAt(&current,
						index).y);
				else if (part == "Wait")
					ParseSpawnInt(tokens, &SpawnSegmentAt(&current,
						index).wait);
			}
		}
		else if (field == "StartAction")
		{
			SpawnSegmentAt(&current, 0).action = value;
		}
		else if (field == "Segment1Action")
		{
			SpawnSegmentAt(&current, 1).action = value;
		}
		else if (field == "Segment2Action")
		{
			SpawnSegmentAt(&current, 2).action = value;
		}
		else if (field == "Segment3Action")
		{
			SpawnSegmentAt(&current, 3).action = value;
		}
	}

	if (active)
		spawns.push_back(current);

	for (const SpawnEntry &spawn : spawns)
	{
		Add(context->result, file, "index " + std::to_string(spawn.index),
			"mapped", "spawn generator");
	}

	context->result->snapshot.spawns = std::move(spawns);
	context->result->snapshot.has_spawns = true;
	context->spawns = true;
}

// ---------------------------------------------------------------------------
// Settings/MobMerc.txt
// ---------------------------------------------------------------------------

void ConvertMerchants(const std::string &sourceRoot, ConvertContext *context)
{
	const std::string file = "Settings/MobMerc.txt";
	const std::string path = ResolvePath(sourceRoot, file);
	std::string text;

	if (!ReadText(path, &text))
	{
		Add(context->result, file, std::string(), "defaulted",
			"legacy merchant file is absent; the pack has no merchants");
		context->result->snapshot.has_merchants = true;
		context->merchants = true;
		return;
	}

	std::vector<MerchantEntry> merchants;
	MerchantEntry current;
	std::set<std::int32_t> itemSlots;
	bool active = false;
	bool bad = false;
	bool hasData = false;
	bool hasName = false;
	bool hasGenerator = false;
	int section = -1;

	auto report = [&](const std::string &status, const std::string &message)
	{
		Add(context->result, file,
			"merchant[" + std::to_string(section) + "]", status, message);
	};

	auto finish = [&]()
	{
		if (!active)
			return;

		if (!bad)
		{
			if (!hasData)
			{
				report("defaulted", "empty merchant section skipped");
			}
			else if (!hasName)
			{
				report("rejected", "merchant section has no MobName");
			}
			else if (!hasGenerator)
			{
				report("rejected", "merchant section has no GenerateIndex");
			}
			else
			{
				report("mapped", "generator "
					+ std::to_string(current.generate_index));
				merchants.push_back(current);
			}
		}

		active = false;
	};

	for (const std::string &line : Lines(text))
	{
		if (line.empty())
			continue;

		if (line[0] == '/')
			continue;

		if (line[0] == '#')
		{
			finish();

			if (section + 1 >= kMaxMerchants)
			{
				Add(context->result, file, line, "rejected",
					"more than " + std::to_string(kMaxMerchants)
						+ " merchant sections");
				break;
			}

			++section;
			current = MerchantEntry();
			current.slot = section;
			itemSlots.clear();
			bad = false;
			hasData = false;
			hasName = false;
			hasGenerator = false;
			active = true;
			continue;
		}

		if (!active)
		{
			Add(context->result, file, line, "rejected",
				"merchant data appears before the first section");
			continue;
		}

		if (bad)
			continue;

		const std::vector<std::string> tokens = Tokens(line);

		if (tokens.empty())
			continue;

		std::string field = Upper(tokens[0]);

		if (!field.empty() && field.back() == ':')
			field.pop_back();

		if (field == "MOBNAME")
		{
			if (tokens.size() < 2)
			{
				report("rejected", "MobName has no value");
				bad = true;
				continue;
			}

			if (static_cast<std::int32_t>(tokens[1].size()) >= kMobNameLength)
			{
				report("rejected", "mob name is longer than "
					+ std::to_string(kMobNameLength - 1) + " bytes");
				bad = true;
				continue;
			}

			current.mob_name = tokens[1];
			hasName = true;
			hasData = true;
		}
		else if (field == "GENERATEINDEX")
		{
			std::int64_t value = 0;

			if (tokens.size() < 2 || !ParseInt(tokens[1], &value)
				|| value < 0 || value > kMaxSpawnIndex)
			{
				report("rejected", "GenerateIndex must be 0-"
					+ std::to_string(kMaxSpawnIndex));
				bad = true;
				continue;
			}

			current.generate_index = static_cast<std::int32_t>(value);
			hasGenerator = true;
			hasData = true;
		}
		else if (field == "RENEWTIME" || field == "REBORNTIME")
		{
			std::int64_t value = 0;

			if (tokens.size() < 2 || !ParseInt(tokens[1], &value)
				|| value < 0 || value > 2147483647)
			{
				report("rejected", field + " must be 0-2147483647");
				bad = true;
				continue;
			}

			if (field == "RENEWTIME")
				current.renew_seconds = static_cast<std::int32_t>(value);
			else
				current.reborn_seconds = static_cast<std::int32_t>(value);

			hasData = true;
		}
		else if (field.size() > 4 && field.compare(0, 5, "ITEM_") == 0)
		{
			std::int64_t slot = 0;

			if (!ParseInt(field.substr(5), &slot) || slot < 0
				|| slot >= kMaxCarrySlots)
			{
				report("rejected", "item slot must be 0-"
					+ std::to_string(kMaxCarrySlots - 1));
				bad = true;
				continue;
			}

			if (tokens.size() != 10 || tokens[8] != "-")
			{
				report("rejected",
					"item line must be: index e0 v0 e1 v1 e2 v2 - stock");
				bad = true;
				continue;
			}

			std::int64_t values[7] = {};
			std::int64_t stock = 0;

			for (int v = 0; v < 7; ++v)
			{
				if (!ParseInt(tokens[static_cast<std::size_t>(v) + 1],
						&values[v]))
				{
					report("rejected", "item line has a non-numeric value");
					bad = true;
					break;
				}
			}

			if (bad)
				continue;

			if (!ParseInt(tokens[9], &stock))
			{
				report("rejected", "item stock is not numeric");
				bad = true;
				continue;
			}

			if (values[0] < 0 || values[0] > kMaxItemIndex)
			{
				report("rejected", "item index must be 0-"
					+ std::to_string(kMaxItemIndex));
				bad = true;
				continue;
			}

			bool effectsOk = true;

			for (int v = 1; v <= 6; ++v)
			{
				if (values[v] < 0 || values[v] > 255)
					effectsOk = false;
			}

			if (!effectsOk)
			{
				report("rejected", "item effects must be 0-255");
				bad = true;
				continue;
			}

			if (stock < 0 || stock > kMaxMerchantStock)
			{
				report("rejected", "stock must be 0-"
					+ std::to_string(kMaxMerchantStock));
				bad = true;
				continue;
			}

			if (!itemSlots.insert(static_cast<std::int32_t>(slot)).second)
			{
				report("rejected", "duplicate item slot "
					+ std::to_string(slot));
				bad = true;
				continue;
			}

			MerchantItem item;
			item.slot = static_cast<std::int32_t>(slot);
			item.item.index = static_cast<std::int32_t>(values[0]);

			for (int e = 0; e < 3; ++e)
			{
				item.item.effects[e].effect
					= static_cast<std::int32_t>(values[1 + e * 2]);
				item.item.effects[e].value
					= static_cast<std::int32_t>(values[2 + e * 2]);
			}

			item.stock = static_cast<std::int32_t>(stock);
			current.items.push_back(std::move(item));
			hasData = true;
		}
	}

	finish();

	for (MerchantEntry &merchant : merchants)
	{
		std::sort(merchant.items.begin(), merchant.items.end(),
			[](const MerchantItem &left, const MerchantItem &right)
			{
				return left.slot < right.slot;
			});
	}

	std::sort(merchants.begin(), merchants.end(),
		[](const MerchantEntry &left, const MerchantEntry &right)
		{
			return left.slot < right.slot;
		});

	Add(context->result, file, std::string(), "mapped",
		"merchant timers are literal seconds; the legacy loader doubled them");

	context->result->snapshot.merchants = std::move(merchants);
	context->result->snapshot.has_merchants = true;
	context->merchants = true;
}

// ---------------------------------------------------------------------------
// Verification helpers
// ---------------------------------------------------------------------------

bool Mismatch(std::string *error, const std::string &table,
	const std::string &field, const std::string &expected,
	const std::string &actual)
{
	if (error != nullptr)
	{
		*error = table + "." + field + ": legacy " + expected
			+ ", pack " + actual;
	}

	return false;
}

template <typename T, std::size_t N>
bool CompareArray(std::string *error, const std::string &table,
	const std::string &field, const std::array<T, N> &legacy,
	const std::array<T, N> &pack)
{
	for (std::size_t i = 0; i < N; ++i)
	{
		if (legacy[i] != pack[i])
			return Mismatch(error, table,
				field + "[" + std::to_string(i) + "]",
				std::to_string(legacy[i]), std::to_string(pack[i]));
	}

	return true;
}

bool CompareItem(std::string *error, const std::string &table,
	const std::string &record, const ItemSpec &legacy, const ItemSpec &pack)
{
	if (legacy.index != pack.index)
		return Mismatch(error, table, record + ".index",
			std::to_string(legacy.index), std::to_string(pack.index));

	for (std::size_t i = 0; i < legacy.effects.size(); ++i)
	{
		if (legacy.effects[i].effect != pack.effects[i].effect)
			return Mismatch(error, table,
				record + ".effect[" + std::to_string(i) + "]",
				std::to_string(legacy.effects[i].effect),
				std::to_string(pack.effects[i].effect));

		if (legacy.effects[i].value != pack.effects[i].value)
			return Mismatch(error, table,
				record + ".value[" + std::to_string(i) + "]",
				std::to_string(legacy.effects[i].value),
				std::to_string(pack.effects[i].value));
	}

	return true;
}

bool CompareMob(std::string *error, const std::string &table,
	const std::string &record, const MobSpec &legacy, const MobSpec &pack)
{
	if (legacy.name != pack.name)
		return Mismatch(error, table, record + ".name", legacy.name,
			pack.name);

	if (legacy.mob_name != pack.mob_name)
		return Mismatch(error, table, record + ".mob_name", legacy.mob_name,
			pack.mob_name);

	const struct
	{
		const char *field;
		std::int32_t left;
		std::int32_t right;
	} scalars[] =
	{
		{ "clan", legacy.clan, pack.clan },
		{ "merchant", legacy.merchant, pack.merchant },
		{ "guild", legacy.guild, pack.guild },
		{ "class", legacy.mob_class, pack.mob_class },
		{ "rsv", legacy.rsv, pack.rsv },
		{ "quest", legacy.quest, pack.quest },
		{ "coin", legacy.coin, pack.coin },
		{ "spx", legacy.spx, pack.spx },
		{ "spy", legacy.spy, pack.spy },
		{ "learned_skill", static_cast<std::int32_t>(legacy.learned_skill),
			static_cast<std::int32_t>(pack.learned_skill) },
		{ "magic", static_cast<std::int32_t>(legacy.magic),
			static_cast<std::int32_t>(pack.magic) },
		{ "score_bonus", legacy.score_bonus, pack.score_bonus },
		{ "special_bonus", legacy.special_bonus, pack.special_bonus },
		{ "skill_bonus", legacy.skill_bonus, pack.skill_bonus },
		{ "critical", legacy.critical, pack.critical },
		{ "save_mana", legacy.save_mana, pack.save_mana },
		{ "guild_level", legacy.guild_level, pack.guild_level },
		{ "regen_hp", legacy.regen_hp, pack.regen_hp },
		{ "regen_mp", legacy.regen_mp, pack.regen_mp }
	};

	for (const auto &scalar : scalars)
	{
		if (scalar.left != scalar.right)
			return Mismatch(error, table, record + "." + scalar.field,
				std::to_string(scalar.left), std::to_string(scalar.right));
	}

	if (legacy.exp != pack.exp)
		return Mismatch(error, table, record + ".exp",
			std::to_string(legacy.exp), std::to_string(pack.exp));

	const struct
	{
		const char *field;
		std::int32_t left;
		std::int32_t right;
	} score[] =
	{
		{ "level", legacy.score.level, pack.score.level },
		{ "ac", legacy.score.ac, pack.score.ac },
		{ "damage", legacy.score.damage, pack.score.damage },
		{ "merchant", legacy.score.merchant, pack.score.merchant },
		{ "attack_run", legacy.score.attack_run, pack.score.attack_run },
		{ "direction", legacy.score.direction, pack.score.direction },
		{ "chaos_rate", legacy.score.chaos_rate, pack.score.chaos_rate },
		{ "max_hp", legacy.score.max_hp, pack.score.max_hp },
		{ "max_mp", legacy.score.max_mp, pack.score.max_mp },
		{ "hp", legacy.score.hp, pack.score.hp },
		{ "mp", legacy.score.mp, pack.score.mp },
		{ "str", legacy.score.str, pack.score.str },
		{ "int", legacy.score.int_, pack.score.int_ },
		{ "dex", legacy.score.dex, pack.score.dex },
		{ "con", legacy.score.con, pack.score.con }
	};

	for (const auto &field : score)
	{
		if (field.left != field.right)
			return Mismatch(error, table,
				record + ".score." + field.field,
				std::to_string(field.left), std::to_string(field.right));
	}

	if (!CompareArray(error, table, record + ".score.special",
			legacy.score.special, pack.score.special)
		|| !CompareArray(error, table, record + ".skill_bar",
			legacy.skill_bar, pack.skill_bar)
		|| !CompareArray(error, table, record + ".resist", legacy.resist,
			pack.resist))
		return false;

	const std::pair<const char *, const std::vector<MobItem> *> slots[] =
	{
		{ "equip", &legacy.equip },
		{ "carry", &legacy.carry }
	};

	const std::pair<const char *, const std::vector<MobItem> *> packSlots[] =
	{
		{ "equip", &pack.equip },
		{ "carry", &pack.carry }
	};

	for (std::size_t s = 0; s < 2; ++s)
	{
		if (slots[s].second->size() != packSlots[s].second->size())
			return Mismatch(error, table,
				record + "." + slots[s].first,
				std::to_string(slots[s].second->size()),
				std::to_string(packSlots[s].second->size()));

		for (std::size_t i = 0; i < slots[s].second->size(); ++i)
		{
			const MobItem &left = (*slots[s].second)[i];
			const MobItem &right = (*packSlots[s].second)[i];
			const std::string item = record + "." + slots[s].first + "["
				+ std::to_string(i) + "]";

			if (left.slot != right.slot)
				return Mismatch(error, table, item + ".slot",
					std::to_string(left.slot), std::to_string(right.slot));

			if (left.index != right.index)
				return Mismatch(error, table, item + ".index",
					std::to_string(left.index),
					std::to_string(right.index));

			for (std::size_t e = 0; e < left.effects.size(); ++e)
			{
				if (left.effects[e].effect != right.effects[e].effect
					|| left.effects[e].value != right.effects[e].value)
					return Mismatch(error, table,
						item + ".effects[" + std::to_string(e) + "]",
						std::to_string(left.effects[e].effect) + ":"
							+ std::to_string(left.effects[e].value),
						std::to_string(right.effects[e].effect) + ":"
							+ std::to_string(right.effects[e].value));
			}
		}
	}

	return true;
}

bool CompareStringArray(std::string *error, const std::string &table,
	const std::string &field, const std::string &legacy,
	const std::string &pack)
{
	return legacy == pack ? true
		: Mismatch(error, table, field, legacy, pack);
}

bool CompareSpawn(std::string *error, const SpawnEntry &legacy,
	const SpawnEntry &pack, const std::string &record)
{
	const struct
	{
		const char *field;
		std::int32_t left;
		std::int32_t right;
	} scalars[] =
	{
		{ "minute_generate", legacy.minute_generate,
			pack.minute_generate },
		{ "max_mobs", legacy.max_mobs, pack.max_mobs },
		{ "min_group", legacy.min_group, pack.min_group },
		{ "max_group", legacy.max_group, pack.max_group },
		{ "route_type", legacy.route_type, pack.route_type },
		{ "formation", legacy.formation, pack.formation }
	};

	for (const auto &field : scalars)
	{
		if (field.left != field.right)
			return Mismatch(error, "spawns", record + "." + field.field,
				std::to_string(field.left), std::to_string(field.right));
	}

	if (!CompareStringArray(error, "spawns", record + ".leader",
			legacy.leader, pack.leader)
		|| !CompareStringArray(error, "spawns", record + ".follower",
			legacy.follower, pack.follower))
		return false;

	if (legacy.segments.size() != pack.segments.size())
		return Mismatch(error, "spawns", record + ".segments",
			std::to_string(legacy.segments.size()),
			std::to_string(pack.segments.size()));

	for (std::size_t i = 0; i < legacy.segments.size(); ++i)
	{
		const SpawnSegment &left = legacy.segments[i];
		const SpawnSegment &right = pack.segments[i];
		const std::string segment = record + ".segment["
			+ std::to_string(i) + "]";

		if (left.x != right.x || left.y != right.y
			|| left.range != right.range || left.wait != right.wait)
			return Mismatch(error, "spawns", segment,
				std::to_string(left.x) + "," + std::to_string(left.y) + ","
					+ std::to_string(left.range) + ","
					+ std::to_string(left.wait),
				std::to_string(right.x) + "," + std::to_string(right.y) + ","
					+ std::to_string(right.range) + ","
					+ std::to_string(right.wait));

		if (!CompareStringArray(error, "spawns", segment + ".action",
				left.action, right.action))
			return false;
	}

	for (std::size_t i = 0; i < kSpawnActions; ++i)
	{
		const std::string action = record + ".action["
			+ std::to_string(i) + "]";

		if (!CompareStringArray(error, "spawns", action + ".fight",
				legacy.fight_action[i], pack.fight_action[i])
			|| !CompareStringArray(error, "spawns", action + ".flee",
				legacy.flee_action[i], pack.flee_action[i])
			|| !CompareStringArray(error, "spawns", action + ".die",
				legacy.die_action[i], pack.die_action[i]))
			return false;
	}

	return true;
}


bool CompareSnapshots(const Snapshot &legacy, const Snapshot &pack,
	std::string *error)
{
	if (legacy.effects.size() != pack.effects.size())
	{
		return Mismatch(error, "effects", "records",
			std::to_string(legacy.effects.size()),
			std::to_string(pack.effects.size()));
	}

	for (std::size_t i = 0; i < legacy.effects.size(); ++i)
	{
		if (legacy.effects[i].id != pack.effects[i].id)
		{
			return Mismatch(error, "effects",
				"record[" + std::to_string(i) + "].id",
				std::to_string(legacy.effects[i].id),
				std::to_string(pack.effects[i].id));
		}

		if (legacy.effects[i].name != pack.effects[i].name)
		{
			return Mismatch(error, "effects",
				"record[" + std::to_string(i) + "].name",
				legacy.effects[i].name, pack.effects[i].name);
		}
	}

	if (legacy.guilds.size() != pack.guilds.size())
	{
		return Mismatch(error, "guilds", "records",
			std::to_string(legacy.guilds.size()),
			std::to_string(pack.guilds.size()));
	}

	for (std::size_t i = 0; i < legacy.guilds.size(); ++i)
	{
		const GuildEntry &left = legacy.guilds[i];
		const GuildEntry &right = pack.guilds[i];
		const std::string record = "record[" + std::to_string(i) + "]";

		if (left.group != right.group || left.server != right.server
			|| left.guild != right.guild)
		{
			return Mismatch(error, "guilds", record + ".key",
				std::to_string(left.group) + "/" + std::to_string(left.server)
					+ "/" + std::to_string(left.guild),
				std::to_string(right.group) + "/"
					+ std::to_string(right.server) + "/"
					+ std::to_string(right.guild));
		}

		for (std::size_t n = 0; n < left.names.size(); ++n)
		{
			if (left.names[n] != right.names[n])
			{
				return Mismatch(error, "guilds",
					record + ".names[" + std::to_string(n) + "]",
					left.names[n], right.names[n]);
			}
		}
	}

	if (legacy.has_rates || pack.has_rates)
	{
		if (!legacy.has_rates || !pack.has_rates)
			return Mismatch(error, "rates", "present", "yes", "no");

		if (!CompareArray(error, "sanctification", "po", legacy.rates.po,
				pack.rates.po)
			|| !CompareArray(error, "sanctification", "pl", legacy.rates.pl,
				pack.rates.pl)
			|| !CompareArray(error, "sanctification", "po_grade",
				legacy.rates.po_grade, pack.rates.po_grade)
			|| !CompareArray(error, "sanctification", "pl_grade",
				legacy.rates.pl_grade, pack.rates.pl_grade)
			|| !CompareArray(error, "quests", "coin", legacy.rates.coin,
				pack.rates.coin)
			|| !CompareArray(error, "composition", "ehre", legacy.rates.ehre,
				pack.rates.ehre)
			|| !CompareArray(error, "composition", "odin", legacy.rates.odin,
				pack.rates.odin)
			|| !CompareArray(error, "composition", "item_sanc",
				legacy.rates.item_sanc, pack.rates.item_sanc)
			|| !CompareArray(error, "composition", "item_sanc_minus",
				legacy.rates.item_sanc_minus, pack.rates.item_sanc_minus)
			|| !CompareArray(error, "composition", "anvil_chance",
				legacy.rates.anvil_chance, pack.rates.anvil_chance))
			return false;

		for (std::size_t rank = 0; rank < kQuestRanks; ++rank)
		{
			if (!CompareArray(error, "quests",
					"exp[" + std::to_string(rank) + "]", legacy.rates.exp[rank],
					pack.rates.exp[rank])
				|| !CompareArray(error, "quests",
					"level[" + std::to_string(rank) + "]",
					legacy.rates.level[rank], pack.rates.level[rank]))
				return false;
		}

		if (legacy.rates.tiny_base != pack.rates.tiny_base
			|| legacy.rates.shany_base != pack.rates.shany_base
			|| legacy.rates.ailyn_base != pack.rates.ailyn_base
			|| legacy.rates.agatha_base != pack.rates.agatha_base)
			return Mismatch(error, "composition", "chance_base",
				std::to_string(legacy.rates.tiny_base), 
				std::to_string(pack.rates.tiny_base));
	}

	if (legacy.init_items.size() != pack.init_items.size())
	{
		return Mismatch(error, "init_items", "records",
			std::to_string(legacy.init_items.size()),
			std::to_string(pack.init_items.size()));
	}

	for (std::size_t i = 0; i < legacy.init_items.size(); ++i)
	{
		const InitItemEntry &left = legacy.init_items[i];
		const InitItemEntry &right = pack.init_items[i];

		if (left.ordinal != right.ordinal || left.index != right.index
			|| left.x != right.x || left.y != right.y
			|| left.rotate != right.rotate)
		{
			return Mismatch(error, "init_items",
				"record[" + std::to_string(i) + "]",
				std::to_string(left.ordinal) + ":" + std::to_string(left.index),
				std::to_string(right.ordinal) + ":"
					+ std::to_string(right.index));
		}
	}

	if (legacy.level_items.size() != pack.level_items.size())
	{
		return Mismatch(error, "level_items", "records",
			std::to_string(legacy.level_items.size()),
			std::to_string(pack.level_items.size()));
	}

	for (std::size_t i = 0; i < legacy.level_items.size(); ++i)
	{
		const LevelItemEntry &left = legacy.level_items[i];
		const LevelItemEntry &right = pack.level_items[i];

		if (left.cls != right.cls || left.build != right.build
			|| left.level != right.level)
		{
			return Mismatch(error, "level_items",
				"record[" + std::to_string(i) + "]", "different key",
				"different key");
		}

		if (!CompareItem(error, "level_items",
				"record[" + std::to_string(i) + "].item", left.item,
				right.item))
			return false;
	}

	if (legacy.castle_quests.size() != pack.castle_quests.size())
	{
		return Mismatch(error, "castle_quests", "records",
			std::to_string(legacy.castle_quests.size()),
			std::to_string(pack.castle_quests.size()));
	}

	for (std::size_t i = 0; i < legacy.castle_quests.size(); ++i)
	{
		const CastleQuestEntry &left = legacy.castle_quests[i];
		const CastleQuestEntry &right = pack.castle_quests[i];
		const std::string record = "record[" + std::to_string(i) + "]";

		if (left.id != right.id || left.mob_initial != right.mob_initial
			|| left.mob_end != right.mob_end || left.boss != right.boss
			|| left.party_prize != right.party_prize
			|| left.quest_time != right.quest_time
			|| left.coin_prize != right.coin_prize
			|| !CompareArray(error, "castle_quests", record + ".exp_prize",
				left.exp_prize, right.exp_prize))
		{
			if (error != nullptr && error->empty())
			{
				*error = "castle_quests." + record + ": field differs";
			}

			return false;
		}

		if (left.prizes.size() != right.prizes.size())
		{
			return Mismatch(error, "castle_quests", record + ".prizes",
				std::to_string(left.prizes.size()),
				std::to_string(right.prizes.size()));
		}

		for (std::size_t p = 0; p < left.prizes.size(); ++p)
		{
			if (left.prizes[p].slot != right.prizes[p].slot)
			{
				return Mismatch(error, "castle_quests",
					record + ".prizes[" + std::to_string(p) + "].slot",
					std::to_string(left.prizes[p].slot),
					std::to_string(right.prizes[p].slot));
			}

			if (!CompareItem(error, "castle_quests",
					record + ".prizes[" + std::to_string(p) + "].item",
					left.prizes[p].item, right.prizes[p].item))
				return false;
		}
	}

	if (legacy.items.size() != pack.items.size())
	{
		return Mismatch(error, "items", "records",
			std::to_string(legacy.items.size()),
			std::to_string(pack.items.size()));
	}

	for (std::size_t i = 0; i < legacy.items.size(); ++i)
	{
		const ItemEntry &left = legacy.items[i];
		const ItemEntry &right = pack.items[i];
		const std::string record = "record[" + std::to_string(i) + "]";

		if (left.index != right.index)
			return Mismatch(error, "items", record + ".index",
				std::to_string(left.index), std::to_string(right.index));

		if (left.name != right.name)
			return Mismatch(error, "items", record + ".name", left.name,
				right.name);

		const struct
		{
			const char *field;
			std::int32_t left;
			std::int32_t right;
		} scalars[] =
		{
			{ "mesh", left.mesh, right.mesh },
			{ "texture", left.texture, right.texture },
			{ "visual_effect", left.visual_effect, right.visual_effect },
			{ "price", left.price, right.price },
			{ "unique", left.unique, right.unique },
			{ "pos", left.pos, right.pos },
			{ "extra", left.extra, right.extra },
			{ "grade", left.grade, right.grade }
		};

		for (const auto &scalar : scalars)
		{
			if (scalar.left != scalar.right)
				return Mismatch(error, "items", record + "." + scalar.field,
					std::to_string(scalar.left),
					std::to_string(scalar.right));
		}

		if (!CompareArray(error, "items", record + ".req", left.req,
				right.req))
			return false;

		for (std::size_t e = 0; e < left.effects.size(); ++e)
		{
			if (left.effects[e].effect != right.effects[e].effect)
				return Mismatch(error, "items",
					record + ".effects[" + std::to_string(e) + "].id",
					std::to_string(left.effects[e].effect),
					std::to_string(right.effects[e].effect));

			if (left.effects[e].value != right.effects[e].value)
				return Mismatch(error, "items",
					record + ".effects[" + std::to_string(e) + "].value",
					std::to_string(left.effects[e].value),
					std::to_string(right.effects[e].value));
		}
	}

	if (legacy.skills.size() != pack.skills.size())
	{
		return Mismatch(error, "skills", "records",
			std::to_string(legacy.skills.size()),
			std::to_string(pack.skills.size()));
	}

	for (std::size_t i = 0; i < legacy.skills.size(); ++i)
	{
		const SkillEntry &left = legacy.skills[i];
		const SkillEntry &right = pack.skills[i];
		const std::string record = "record[" + std::to_string(i) + "]";

		if (left.index != right.index)
			return Mismatch(error, "skills", record + ".index",
				std::to_string(left.index), std::to_string(right.index));

		const struct
		{
			const char *field;
			std::int32_t left;
			std::int32_t right;
		} scalars[] =
		{
			{ "skill_point", left.skill_point, right.skill_point },
			{ "target_type", left.target_type, right.target_type },
			{ "mana", left.mana, right.mana },
			{ "delay", left.delay, right.delay },
			{ "range", left.range, right.range },
			{ "instance_type", left.instance_type, right.instance_type },
			{ "instance_value", left.instance_value, right.instance_value },
			{ "tick_type", left.tick_type, right.tick_type },
			{ "tick_value", left.tick_value, right.tick_value },
			{ "affect_type", left.affect_type, right.affect_type },
			{ "affect_value", left.affect_value, right.affect_value },
			{ "affect_time", left.affect_time, right.affect_time },
			{ "instance_attribute", left.instance_attribute,
				right.instance_attribute },
			{ "tick_attribute", left.tick_attribute, right.tick_attribute },
			{ "aggressive", left.aggressive, right.aggressive },
			{ "max_target", left.max_target, right.max_target },
			{ "party", left.party, right.party },
			{ "affect_resist", left.affect_resist, right.affect_resist },
			{ "passive", left.passive, right.passive }
		};

		for (const auto &scalar : scalars)
		{
			if (scalar.left != scalar.right)
				return Mismatch(error, "skills", record + "." + scalar.field,
					std::to_string(scalar.left),
					std::to_string(scalar.right));
		}

		if (!CompareArray(error, "skills", record + ".action", left.action,
				right.action))
			return false;
	}

	if (legacy.messages.size() != pack.messages.size())
	{
		return Mismatch(error, "messages", "records",
			std::to_string(legacy.messages.size()),
			std::to_string(pack.messages.size()));
	}

	for (std::size_t i = 0; i < legacy.messages.size(); ++i)
	{
		if (legacy.messages[i].id != pack.messages[i].id)
			return Mismatch(error, "messages", "record[" + std::to_string(i)
				+ "].id", std::to_string(legacy.messages[i].id),
				std::to_string(pack.messages[i].id));

		if (legacy.messages[i].text != pack.messages[i].text)
			return Mismatch(error, "messages", "record[" + std::to_string(i)
				+ "].text", legacy.messages[i].text,
				pack.messages[i].text);
	}

	if (legacy.mob_names.size() != pack.mob_names.size())
	{
		return Mismatch(error, "mob_names", "records",
			std::to_string(legacy.mob_names.size()),
			std::to_string(pack.mob_names.size()));
	}

	for (std::size_t i = 0; i < legacy.mob_names.size(); ++i)
	{
		const MobNameEntry &left = legacy.mob_names[i];
		const MobNameEntry &right = pack.mob_names[i];
		const std::string record = "record[" + std::to_string(i) + "]";

		if (left.id != right.id)
			return Mismatch(error, "mob_names", record + ".id",
				std::to_string(left.id), std::to_string(right.id));

		if (left.name != right.name)
			return Mismatch(error, "mob_names", record + ".name", left.name,
				right.name);

		if (left.display != right.display)
			return Mismatch(error, "mob_names", record + ".display",
				left.display, right.display);
	}

	if (legacy.mobs.size() != pack.mobs.size())
	{
		return Mismatch(error, "mobs", "records",
			std::to_string(legacy.mobs.size()),
			std::to_string(pack.mobs.size()));
	}

	for (std::size_t i = 0; i < legacy.mobs.size(); ++i)
	{
		const MobEntry &left = legacy.mobs[i];
		const MobEntry &right = pack.mobs[i];
		const std::string record = "record[" + std::to_string(i) + "]";

		if (left.ns != right.ns || left.mob.name != right.mob.name)
			return Mismatch(error, "mobs", record + ".key",
				left.ns + "/" + left.mob.name,
				right.ns + "/" + right.mob.name);

		if (!CompareMob(error, "mobs", record, left.mob, right.mob))
			return false;
	}

	if (legacy.summons.size() != pack.summons.size())
	{
		return Mismatch(error, "summons", "records",
			std::to_string(legacy.summons.size()),
			std::to_string(pack.summons.size()));
	}

	for (std::size_t i = 0; i < legacy.summons.size(); ++i)
	{
		const SummonEntry &left = legacy.summons[i];
		const SummonEntry &right = pack.summons[i];
		const std::string record = "slot " + std::to_string(left.slot);

		if (left.slot != right.slot)
			return Mismatch(error, "summons", record + ".slot",
				std::to_string(left.slot), std::to_string(right.slot));

		if (!CompareMob(error, "summons", record, left.mob, right.mob))
			return false;
	}

	if (legacy.has_base_mobs || pack.has_base_mobs)
	{
		if (legacy.base_mobs.size() != pack.base_mobs.size())
			return Mismatch(error, "base_mobs", "records",
				std::to_string(legacy.base_mobs.size()),
				std::to_string(pack.base_mobs.size()));

		for (std::size_t i = 0; i < legacy.base_mobs.size(); ++i)
		{
			const BaseMobEntry &left = legacy.base_mobs[i];
			const BaseMobEntry &right = pack.base_mobs[i];
			const std::string record = "class "
				+ std::to_string(left.cls);

			if (left.cls != right.cls)
				return Mismatch(error, "base_mobs", record + ".class",
					std::to_string(left.cls), std::to_string(right.cls));

			if (!CompareMob(error, "base_mobs", record, left.mob, right.mob))
				return false;
		}
	}

	if (legacy.spawns.size() != pack.spawns.size())
	{
		return Mismatch(error, "spawns", "records",
			std::to_string(legacy.spawns.size()),
			std::to_string(pack.spawns.size()));
	}

	for (std::size_t i = 0; i < legacy.spawns.size(); ++i)
	{
		const SpawnEntry &left = legacy.spawns[i];
		const SpawnEntry &right = pack.spawns[i];
		const std::string record = "index " + std::to_string(left.index);

		if (left.index != right.index)
			return Mismatch(error, "spawns", record + ".index",
				std::to_string(left.index), std::to_string(right.index));

		if (!CompareSpawn(error, left, right, record))
			return false;
	}

	if (legacy.merchants.size() != pack.merchants.size())
	{
		return Mismatch(error, "merchants", "records",
			std::to_string(legacy.merchants.size()),
			std::to_string(pack.merchants.size()));
	}

	for (std::size_t i = 0; i < legacy.merchants.size(); ++i)
	{
		const MerchantEntry &left = legacy.merchants[i];
		const MerchantEntry &right = pack.merchants[i];
		const std::string record = "slot " + std::to_string(left.slot);

		if (left.slot != right.slot)
			return Mismatch(error, "merchants", record + ".slot",
				std::to_string(left.slot), std::to_string(right.slot));

		if (left.mob_name != right.mob_name)
			return Mismatch(error, "merchants", record + ".mob_name",
				left.mob_name, right.mob_name);

		if (left.generate_index != right.generate_index)
			return Mismatch(error, "merchants", record + ".generate_index",
				std::to_string(left.generate_index),
				std::to_string(right.generate_index));

		if (left.renew_seconds != right.renew_seconds)
			return Mismatch(error, "merchants", record + ".renew_seconds",
				std::to_string(left.renew_seconds),
				std::to_string(right.renew_seconds));

		if (left.reborn_seconds != right.reborn_seconds)
			return Mismatch(error, "merchants", record + ".reborn_seconds",
				std::to_string(left.reborn_seconds),
				std::to_string(right.reborn_seconds));

		if (left.items.size() != right.items.size())
			return Mismatch(error, "merchants", record + ".items",
				std::to_string(left.items.size()),
				std::to_string(right.items.size()));

		for (std::size_t s = 0; s < left.items.size(); ++s)
		{
			const MerchantItem &expected = left.items[s];
			const MerchantItem &actual = right.items[s];
			const std::string itemRecord = record + ".item["
				+ std::to_string(expected.slot) + "]";

			if (expected.slot != actual.slot)
				return Mismatch(error, "merchants", itemRecord + ".slot",
					std::to_string(expected.slot),
					std::to_string(actual.slot));

			if (expected.stock != actual.stock)
				return Mismatch(error, "merchants", itemRecord + ".stock",
					std::to_string(expected.stock),
					std::to_string(actual.stock));

			if (!CompareItem(error, "merchants", itemRecord + ".item",
					expected.item, actual.item))
				return false;
		}
	}

	if (legacy.has_maps != pack.has_maps)
	{
		return Mismatch(error, "maps", "present",
			legacy.has_maps ? "yes" : "no", pack.has_maps ? "yes" : "no");
	}

	if (legacy.has_maps)
	{
		if (legacy.maps.heightmap.file != pack.maps.heightmap.file)
		{
			return Mismatch(error, "maps", "heightmap.file",
				legacy.maps.heightmap.file, pack.maps.heightmap.file);
		}

		if (legacy.maps.attribute_map.file != pack.maps.attribute_map.file)
		{
			return Mismatch(error, "maps", "attribute_map.file",
				legacy.maps.attribute_map.file,
				pack.maps.attribute_map.file);
		}

		if (legacy.maps.heightmap.bytes.size()
			!= pack.maps.heightmap.bytes.size())
		{
			return Mismatch(error, "maps", "heightmap.bytes.size",
				std::to_string(legacy.maps.heightmap.bytes.size()),
				std::to_string(pack.maps.heightmap.bytes.size()));
		}

		if (legacy.maps.heightmap.bytes != pack.maps.heightmap.bytes)
		{
			return Mismatch(error, "maps", "heightmap.bytes", "legacy bytes",
				"pack bytes");
		}

		if (legacy.maps.attribute_map.bytes.size()
			!= pack.maps.attribute_map.bytes.size())
		{
			return Mismatch(error, "maps", "attribute_map.bytes.size",
				std::to_string(legacy.maps.attribute_map.bytes.size()),
				std::to_string(pack.maps.attribute_map.bytes.size()));
		}

		if (legacy.maps.attribute_map.bytes
			!= pack.maps.attribute_map.bytes)
		{
			return Mismatch(error, "maps", "attribute_map.bytes",
				"legacy bytes", "pack bytes");
		}
	}

	return true;
}

bool WriteText(const std::string &path, const std::string &text,
	std::string *error)
{
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);

	if (!stream)
	{
		if (error != nullptr)
			*error = "cannot write " + path;

		return false;
	}

	stream.write(text.data(), static_cast<std::streamsize>(text.size()));

	if (!stream)
	{
		if (error != nullptr)
			*error = "cannot write " + path;

		return false;
	}

	return true;
}

bool WriteBinary(const std::string &path,
	const std::vector<unsigned char> &bytes, std::string *error)
{
	std::error_code code;
	std::filesystem::create_directories(
		std::filesystem::path(path).parent_path(), code);

	if (code)
	{
		if (error != nullptr)
			*error = "cannot create the directory for " + path;

		return false;
	}

	std::ofstream stream(path, std::ios::binary | std::ios::trunc);

	if (!stream)
	{
		if (error != nullptr)
			*error = "cannot write " + path;

		return false;
	}

	if (!bytes.empty())
	{
		stream.write(reinterpret_cast<const char *>(bytes.data()),
			static_cast<std::streamsize>(bytes.size()));
	}

	if (!stream)
	{
		if (error != nullptr)
			*error = "cannot write " + path;

		return false;
	}

	return true;
}

struct PackFile
{
	PackId id;
	const char *file;
};

const PackFile kPackFiles[] =
{
	{ PackId::Effects, "effects.toml" },
	{ PackId::Rates, "rates.toml" },
	{ PackId::Guilds, "guilds.toml" },
	{ PackId::InitItems, "init_items.toml" },
	{ PackId::LevelItems, "level_items.toml" },
	{ PackId::CastleQuests, "castle_quests.toml" },
	{ PackId::Items, "items.toml" },
	{ PackId::Skills, "skills.toml" },
	{ PackId::Messages, "messages.toml" },
	{ PackId::MobNames, "mob_names.toml" },
	{ PackId::Mobs, "mobs.toml" },
	{ PackId::Summons, "summons.toml" },
	{ PackId::BaseMobs, "base_mobs.toml" },
	{ PackId::Spawns, "spawns.toml" },
	{ PackId::Merchants, "merchants.toml" },
	{ PackId::Maps, "maps.toml" }
};

bool Present(const Snapshot &snapshot, PackId id)
{
	switch (id)
	{
	case PackId::Effects: return snapshot.has_effects;
	case PackId::Rates: return snapshot.has_rates;
	case PackId::Guilds: return snapshot.has_guilds;
	case PackId::InitItems: return snapshot.has_init_items;
	case PackId::LevelItems: return snapshot.has_level_items;
	case PackId::CastleQuests: return snapshot.has_castle_quests;
	case PackId::Items: return snapshot.has_items;
	case PackId::Skills: return snapshot.has_skills;
	case PackId::Messages: return snapshot.has_messages;
	case PackId::MobNames: return snapshot.has_mob_names;
	case PackId::Mobs: return snapshot.has_mobs;
	case PackId::Summons: return snapshot.has_summons;
	case PackId::BaseMobs: return snapshot.has_base_mobs;
	case PackId::Spawns: return snapshot.has_spawns;
	case PackId::Merchants: return snapshot.has_merchants;
	case PackId::Maps: return snapshot.has_maps;
	case PackId::Unknown: break;
	}

	return false;
}

std::vector<std::string> Consumers(PackId id)
{
	if (id == PackId::Effects || id == PackId::Guilds
		|| id == PackId::InitItems || id == PackId::Items
		|| id == PackId::Skills)
		return { "dbsrv", "tmsrv" };

	if (id == PackId::Mobs || id == PackId::Summons
		|| id == PackId::Spawns || id == PackId::Merchants
		|| id == PackId::Maps)
		return { "tmsrv" };

	if (id == PackId::BaseMobs)
		return { "dbsrv" };

	return { "tmsrv" };
}

std::string FindLegacyMapFile(const std::filesystem::path &directory,
	const std::string &name)
{
	std::error_code code;

	if (!std::filesystem::is_directory(directory, code))
		return std::string();

	const std::string wanted = Lower(name);
	std::filesystem::directory_iterator it(directory, code);
	const std::filesystem::directory_iterator end;

	for (; !code && it != end; it.increment(code))
	{
		std::error_code typeCode;

		if (!it->is_regular_file(typeCode))
			continue;

		if (Lower(it->path().filename().string()) == wanted)
			return it->path().string();
	}

	return std::string();
}

std::vector<std::string> LegacyMapCandidates(const std::string &sourceRoot,
	const char *name)
{
	const std::filesystem::path root(sourceRoot);
	const std::filesystem::path directories[] =
	{
		root,
		root / "TMSRV" / "Run",
		root / "TMSrv" / "Run",
		root / "Tmsrv" / "run"
	};

	std::vector<std::string> candidates;
	std::set<std::string> seen;

	for (const std::filesystem::path &directory : directories)
	{
		const std::string path = FindLegacyMapFile(directory, name);

		if (path.empty())
			continue;

		std::error_code code;
		const std::filesystem::path canonical
			= std::filesystem::weakly_canonical(path, code);
		const std::string key = Lower(code ? path : canonical.string());

		if (seen.insert(key).second)
			candidates.push_back(path);
	}

	return candidates;
}

enum class SidecarStatus
{
	Missing,
	Loaded,
	Rejected
};

SidecarStatus LoadLegacyMapSidecar(const std::string &sourceRoot,
	const char *name, std::int32_t expectedSize, MapSidecar *sidecar,
	ConvertResult *result)
{
	const std::vector<std::string> candidates
		= LegacyMapCandidates(sourceRoot, name);

	if (candidates.empty())
		return SidecarStatus::Missing;

	std::vector<unsigned char> selected;
	std::string used;

	for (const std::string &candidate : candidates)
	{
		std::vector<unsigned char> bytes;

		if (!ReadBinary(candidate, &bytes))
		{
			Add(result, name, candidate, "rejected",
				"cannot read the legacy map file");
			return SidecarStatus::Rejected;
		}

		if (bytes.size() != static_cast<std::size_t>(expectedSize))
		{
			Add(result, name, candidate, "rejected",
				"size " + std::to_string(bytes.size()) + "; expected "
					+ std::to_string(expectedSize));
			return SidecarStatus::Rejected;
		}

		if (selected.empty())
		{
			selected = std::move(bytes);
			used = candidate;
			continue;
		}

		if (bytes != selected)
		{
			Add(result, name, candidate, "rejected",
				"conflicts with the copy selected from " + used);
			return SidecarStatus::Rejected;
		}
	}

	sidecar->size = expectedSize;
	sidecar->sha256 = Sha256Hex(selected.data(), selected.size());
	sidecar->bytes = std::move(selected);
	Add(result, name, used, "mapped",
		std::to_string(expectedSize) + " bytes");
	return SidecarStatus::Loaded;
}

void ConvertMaps(const std::string &sourceRoot, ConvertContext *context)
{
	MapData maps;
	const SidecarStatus height = LoadLegacyMapSidecar(sourceRoot,
		"heightmap.dat", kHeightmapBytes, &maps.heightmap, context->result);

	if (height == SidecarStatus::Rejected)
		return;

	const SidecarStatus attribute = LoadLegacyMapSidecar(sourceRoot,
		"AttributeMap.dat", kAttributeMapBytes, &maps.attribute_map,
		context->result);

	if (attribute == SidecarStatus::Rejected)
		return;

	if (height == SidecarStatus::Missing || attribute == SidecarStatus::Missing)
	{
		if (height == SidecarStatus::Missing
			&& attribute == SidecarStatus::Missing)
		{
			Add(context->result, "heightmap.dat", std::string(), "defaulted",
				"legacy map file is absent; the maps pack was not generated");
			Add(context->result, "AttributeMap.dat", std::string(),
				"defaulted",
				"legacy map file is absent; the maps pack was not generated");
			return;
		}

		Add(context->result,
			height == SidecarStatus::Missing
				? "heightmap.dat" : "AttributeMap.dat",
			std::string(), "rejected",
			"the maps pack needs both legacy map files");
		return;
	}

	maps.heightmap.file = "maps/world.heightmap";
	maps.attribute_map.file = "maps/world.attribute";
	context->result->snapshot.maps = std::move(maps);
	context->result->snapshot.has_maps = true;
	context->maps = true;
}

} // namespace

bool ConvertLegacy(const std::string &sourceRoot, ConvertResult *result)
{
	if (result == nullptr)
		return false;

	*result = ConvertResult();
	ConvertContext context;
	context.result = result;

	ConvertEffects(sourceRoot, &context);
	ConvertGuilds(sourceRoot, &context);
	ConvertInitItems(sourceRoot, &context);
	ConvertRates(sourceRoot, &context);
	ConvertLevelItems(sourceRoot, &context);
	ConvertCastleQuests(sourceRoot, &context);
	ConvertItems(sourceRoot, &context);
	ConvertSkills(sourceRoot, &context);
	ConvertMessages(sourceRoot, &context);
	ConvertMobNames(sourceRoot, &context);
	ConvertMobs(sourceRoot, &context);
	ConvertSummons(sourceRoot, &context);
	ConvertBaseMobs(sourceRoot, &context);
	ConvertSpawns(sourceRoot, &context);
	ConvertMerchants(sourceRoot, &context);
	ConvertMaps(sourceRoot, &context);

	result->snapshot.manifest_path = ResolvePath(sourceRoot, "content");
	result->ok = result->rejected == 0;

	if (!result->ok)
	{
		result->error = "the legacy tree rejected "
			+ std::to_string(result->rejected) + " record(s)";
	}

	return result->ok;
}

bool WritePackSet(const Snapshot &snapshot, const std::string &root,
	bool overwrite, std::string *error)
{
	std::error_code code;
	std::filesystem::create_directories(root, code);

	if (code)
	{
		if (error != nullptr)
			*error = "cannot create " + root + ": " + code.message();

		return false;
	}

	const std::string manifestPath = ResolvePath(root, "manifest.toml");

	if (!overwrite)
	{
		if (std::filesystem::exists(manifestPath))
		{
			if (error != nullptr)
				*error = "refusing to overwrite existing " + manifestPath;

			return false;
		}

		for (const PackFile &file : kPackFiles)
		{
			if (!Present(snapshot, file.id))
				continue;

			const std::string path = ResolvePath(root, file.file);

			if (std::filesystem::exists(path))
			{
				if (error != nullptr)
					*error = "refusing to overwrite existing " + path;

				return false;
			}
		}

		if (snapshot.has_maps)
		{
			const MapSidecar *sidecars[] =
			{
				&snapshot.maps.heightmap,
				&snapshot.maps.attribute_map
			};

			for (const MapSidecar *sidecar : sidecars)
			{
				const std::string path = ResolvePath(root, sidecar->file);

				if (std::filesystem::exists(path))
				{
					if (error != nullptr)
						*error = "refusing to overwrite existing " + path;

					return false;
				}
			}
		}
	}

	std::vector<ManifestEntry> entries;
	std::vector<std::pair<std::string, std::string>> writes;

	for (const PackFile &file : kPackFiles)
	{
		if (!Present(snapshot, file.id))
			continue;

		const SerializedPack serialized = SerializePack(file.id, snapshot);
		const std::string path = ResolvePath(root, file.file);

		ManifestEntry entry;
		entry.id = file.id;
		entry.file = file.file;
		entry.records = serialized.records;
		entry.sha256 = Sha256Hex(serialized.text);
		entry.consumers = Consumers(file.id);
		entries.push_back(entry);
		writes.emplace_back(path, serialized.text);
	}

	if (snapshot.has_maps)
	{
		if (!WriteBinary(ResolvePath(root, snapshot.maps.heightmap.file),
				snapshot.maps.heightmap.bytes, error))
			return false;

		if (!WriteBinary(ResolvePath(root, snapshot.maps.attribute_map.file),
				snapshot.maps.attribute_map.bytes, error))
			return false;
	}

	for (const auto &write : writes)
	{
		if (!WriteText(write.first, write.second, error))
			return false;
	}

	if (!WriteText(manifestPath, SerializeManifest(snapshot.content_version,
			entries), error))
		return false;

	return true;
}

bool VerifyPackSet(const std::string &sourceRoot, const std::string &packRoot,
	std::string *error)
{
	ConvertResult legacy;

	if (!ConvertLegacy(sourceRoot, &legacy))
	{
		if (error != nullptr)
		{
			*error = legacy.error;

			for (const RecordReport &report : legacy.reports)
			{
				if (report.status == "rejected")
				{
					*error += ": " + report.file + " " + report.record
						+ ": " + report.message;
					break;
				}
			}
		}

		return false;
	}

	Snapshot pack;
	Diagnostic diagnostic;
	const std::string manifestPath = ResolvePath(packRoot, "manifest.toml");

	if (!LoadSnapshotForAll(packRoot, manifestPath, true, &pack, &diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return false;
	}

	return CompareSnapshots(legacy.snapshot, pack, error);
}

bool LintPackSet(const std::string &packRoot, std::string *error,
	std::vector<std::string> *warnings)
{
	Snapshot pack;
	Diagnostic diagnostic;
	const std::string manifestPath = ResolvePath(packRoot, "manifest.toml");

	if (!LoadSnapshotForAll(packRoot, manifestPath, true, &pack, &diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return false;
	}

	// Referential checks that a single pack cannot make on its own.
	for (const LevelItemEntry &entry : pack.level_items)
	{
		if (entry.item.index == 0)
		{
			if (error != nullptr)
			{
				*error = "level_items: class " + std::to_string(entry.cls)
					+ " build " + std::to_string(entry.build) + " level "
					+ std::to_string(entry.level) + " has the empty item index";
			}

			return false;
		}
	}

	for (const CastleQuestEntry &quest : pack.castle_quests)
	{
		if (quest.mob_end != 0 && quest.mob_initial > quest.mob_end)
		{
			if (error != nullptr)
			{
				*error = "castle_quests: quest " + std::to_string(quest.id)
					+ " has mob_initial greater than mob_end";
			}

			return false;
		}
	}

	for (const MerchantEntry &merchant : pack.merchants)
	{
		if (pack.has_spawns
			&& FindSpawn(pack, merchant.generate_index) == nullptr)
		{
			if (error != nullptr)
			{
				*error = "merchants: merchant["
					+ std::to_string(merchant.slot) + "] names spawn generator "
					+ std::to_string(merchant.generate_index)
					+ ", which is absent from the spawns pack";
			}

			return false;
		}

		if (FindMob(pack, "npc", merchant.mob_name) == nullptr
			&& warnings != nullptr)
		{
			warnings->push_back("merchants: merchant["
				+ std::to_string(merchant.slot) + "].mob_name \""
				+ merchant.mob_name
				+ "\" is absent from the npc mobs pack");
		}
	}

	return true;
}

} // namespace content
