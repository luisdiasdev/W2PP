#include "Packs.h"

#include "Toml.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <set>
#include <tuple>

namespace content
{
namespace
{

bool ParseEffects(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "effects";

	if (!detail::CheckKeys(root, { "effect" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "effect", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	if (static_cast<std::int32_t>(records->size()) > kMaxEffectIndex)
	{
		return detail::Fail(diagnostic, pack, file, std::string(), "effect",
			"too many effect records; the table holds at most "
				+ std::to_string(kMaxEffectIndex),
			"0-" + std::to_string(kMaxEffectIndex - 1) + " records");
	}

	std::vector<EffectEntry> parsed;
	std::set<std::int32_t> ids;
	std::set<std::string> names;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "effect[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "effect",
				"expected a table");
		}

		if (!detail::CheckKeys(*table, { "id", "name" }, pack, file, record,
				diagnostic))
			return false;

		std::int64_t id = 0;
		std::string name;

		if (!detail::GetInt(*table, "id", 0, kMaxEffectIndex - 1, true, pack,
				file, record, &id, diagnostic))
			return false;

		if (!detail::GetString(*table, "name", true, &name, pack, file, record,
				diagnostic))
			return false;

		if (name.empty())
		{
			return detail::Fail(diagnostic, pack, file, record, "name",
				"must not be empty");
		}

		if (static_cast<std::int32_t>(name.size()) >= kEffectNameLength)
		{
			return detail::Fail(diagnostic, pack, file, record, "name",
				"name is too long; the table holds at most "
					+ std::to_string(kEffectNameLength - 1) + " bytes",
				"up to " + std::to_string(kEffectNameLength - 1) + " bytes");
		}

		if (!ids.insert(static_cast<std::int32_t>(id)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "id",
				"duplicate effect id " + std::to_string(id));
		}

		if (!names.insert(name).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "name",
				"duplicate effect name \"" + name + "\"");
		}

		EffectEntry entry;
		entry.id = static_cast<std::int32_t>(id);
		entry.name = std::move(name);
		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const EffectEntry &left, const EffectEntry &right)
		{
			return left.id < right.id;
		});

	snapshot->effects = std::move(parsed);
	snapshot->has_effects = true;
	return true;
}

bool ParseGuilds(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "guilds";

	if (!detail::CheckKeys(root, { "guild" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "guild", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<GuildEntry> parsed;
	std::set<std::tuple<int, int, int>> keys;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "guild[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "guild",
				"expected a table");
		}

		if (!detail::CheckKeys(*table,
				{ "group", "server", "guild", "names" }, pack, file, record,
				diagnostic))
			return false;

		std::int64_t group = 0;
		std::int64_t server = 0;
		std::int64_t guild = 0;

		if (!detail::GetInt(*table, "group", 0, kMaxGuildGroups - 1, true, pack,
				file, record, &group, diagnostic))
			return false;

		if (!detail::GetInt(*table, "server", 0, kMaxGuildServers - 1, true,
				pack, file, record, &server, diagnostic))
			return false;

		if (!detail::GetInt(*table, "guild", 0, kMaxGuilds - 1, true, pack,
				file, record, &guild, diagnostic))
			return false;

		const toml::array *names = detail::GetArray(*table, "names", true, pack,
			file, record, diagnostic);

		if (names == nullptr)
			return false;

		if (names->size() < 1 || names->size() > 4)
		{
			return detail::Fail(diagnostic, pack, file, record, "names",
				"found " + std::to_string(names->size())
					+ " names; expected 1-4", "1-4 names");
		}

		GuildEntry entry;
		entry.group = static_cast<std::int32_t>(group);
		entry.server = static_cast<std::int32_t>(server);
		entry.guild = static_cast<std::int32_t>(guild);

		const auto key = std::make_tuple(entry.group, entry.server, entry.guild);

		if (!keys.insert(key).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "guild",
				"duplicate guild key " + std::to_string(entry.group) + " "
					+ std::to_string(entry.server) + " "
					+ std::to_string(entry.guild));
		}

		for (std::size_t n = 0; n < names->size(); ++n)
		{
			const std::optional<std::string> name =
				(*names)[n].value<std::string>();

			if (!name)
			{
				return detail::Fail(diagnostic, pack, file, record,
					"names[" + std::to_string(n) + "]",
					"expected a string");
			}

			if (n == 0 && name->empty())
			{
				return detail::Fail(diagnostic, pack, file, record,
					"names[0]", "the server-side name must not be empty");
			}

			if (static_cast<std::int32_t>(name->size()) > kGuildNameLength - 1)
			{
				return detail::Fail(diagnostic, pack, file, record,
					"names[" + std::to_string(n) + "]",
					"client-facing guild name is too long",
					"up to " + std::to_string(kGuildNameLength - 1)
						+ " bytes");
			}

			entry.names[n] = *name;
		}

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const GuildEntry &left, const GuildEntry &right)
		{
			return std::tie(left.group, left.server, left.guild)
				< std::tie(right.group, right.server, right.guild);
		});

	snapshot->guilds = std::move(parsed);
	snapshot->has_guilds = true;
	return true;
}

bool ParseRates(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "rates";

	if (!detail::CheckKeys(root,
			{ "sanctification", "quests", "composition" }, pack, file,
			std::string(), diagnostic))
		return false;

	const toml::table *sanc = nullptr;
	const toml::table *quests = nullptr;
	const toml::table *composition = nullptr;

	for (const char *name : { "sanctification", "quests", "composition" })
	{
		const toml::node *node = root.get(name);

		if (node == nullptr || node->as_table() == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, std::string(), name,
				"missing required table");
		}

		if (std::string(name) == "sanctification")
			sanc = node->as_table();
		else if (std::string(name) == "quests")
			quests = node->as_table();
		else
			composition = node->as_table();
	}

	if (!detail::CheckKeys(*sanc, { "po", "pl", "po_grade", "pl_grade" }, pack,
			file, "sanctification", diagnostic))
		return false;

	if (!detail::CheckKeys(*quests, { "exp", "coin", "level" }, pack, file,
			"quests", diagnostic))
		return false;

	if (!detail::CheckKeys(*composition,
			{ "tiny_base", "shany_base", "ailyn_base", "agatha_base", "ehre",
				"odin", "item_sanc", "item_sanc_minus", "anvil_chance" },
			pack, file, "composition", diagnostic))
		return false;

	RatesData rates;

	if (!detail::GetIntArray(*sanc, "po", kSancSlots, 0, 100, pack, file,
			"sanctification", rates.po.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*sanc, "pl", kSancSlots, 0, 100, pack, file,
			"sanctification", rates.pl.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*sanc, "po_grade", kSancGrades, 0, 9, pack, file,
			"sanctification", rates.po_grade.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*sanc, "pl_grade", kSancGrades, 0, 9, pack, file,
			"sanctification", rates.pl_grade.data(), diagnostic))
		return false;

	const toml::array *exp = detail::GetArray(*quests, "exp", true, pack, file,
		"quests", diagnostic);

	if (exp == nullptr)
		return false;

	if (exp->size() != kQuestRanks)
	{
		return detail::Fail(diagnostic, pack, file, "quests", "exp",
			"found " + std::to_string(exp->size()) + " ranks; expected "
				+ std::to_string(kQuestRanks),
			std::to_string(kQuestRanks) + " rows of 2 values");
	}

	for (std::size_t rank = 0; rank < exp->size(); ++rank)
	{
		const toml::array *row = (*exp)[rank].as_array();

		if (row == nullptr || row->size() != kQuestExpValues)
		{
			return detail::Fail(diagnostic, pack, file,
				"quests.exp[" + std::to_string(rank) + "]", "exp",
				"expected " + std::to_string(kQuestExpValues)
					+ " integer values");
		}

		for (std::size_t i = 0; i < kQuestExpValues; ++i)
		{
			const std::optional<std::int64_t> value =
				(*row)[i].value<std::int64_t>();

			if (!value || *value < 0 || *value >= 2000000000)
			{
				return detail::Fail(diagnostic, pack, file,
					"quests.exp[" + std::to_string(rank) + "]["
						+ std::to_string(i) + "]",
					"value is outside the accepted range", "0-1999999999");
			}

			rates.exp[rank][i] = static_cast<std::int32_t>(*value);
		}
	}

	if (!detail::GetIntArray(*quests, "coin", kQuestRanks, 0, 2000000000,
			pack, file, "quests", rates.coin.data(), diagnostic))
		return false;

	const toml::array *levels = detail::GetArray(*quests, "level", true, pack,
		file, "quests", diagnostic);

	if (levels == nullptr)
		return false;

	if (levels->size() != kQuestRanks)
	{
		return detail::Fail(diagnostic, pack, file, "quests", "level",
			"found " + std::to_string(levels->size()) + " ranks; expected "
				+ std::to_string(kQuestRanks),
			std::to_string(kQuestRanks) + " rows of 4 values");
	}

	for (std::size_t rank = 0; rank < levels->size(); ++rank)
	{
		const toml::array *row = (*levels)[rank].as_array();

		if (row == nullptr || row->size() != kQuestLevelValues)
		{
			return detail::Fail(diagnostic, pack, file,
				"quests.level[" + std::to_string(rank) + "]", "level",
				"expected " + std::to_string(kQuestLevelValues)
					+ " integer values");
		}

		for (std::size_t i = 0; i < kQuestLevelValues; ++i)
		{
			const std::optional<std::int64_t> value =
				(*row)[i].value<std::int64_t>();

			if (!value || *value < 0 || *value > kMaxLevel)
			{
				return detail::Fail(diagnostic, pack, file,
					"quests.level[" + std::to_string(rank) + "]["
						+ std::to_string(i) + "]",
					"value is outside the accepted range",
					"0-" + std::to_string(kMaxLevel));
			}

			rates.level[rank][i] = static_cast<std::int32_t>(*value);
		}
	}

	std::int64_t tiny = 0;
	std::int64_t shany = 0;
	std::int64_t ailyn = 0;
	std::int64_t agatha = 0;

	if (!detail::GetInt(*composition, "tiny_base", 0, 100, true, pack, file,
			"composition", &tiny, diagnostic))
		return false;

	if (!detail::GetInt(*composition, "shany_base", 0, 100, true, pack, file,
			"composition", &shany, diagnostic))
		return false;

	if (!detail::GetInt(*composition, "ailyn_base", 0, 100, true, pack, file,
			"composition", &ailyn, diagnostic))
		return false;

	if (!detail::GetInt(*composition, "agatha_base", 0, 100, true, pack, file,
			"composition", &agatha, diagnostic))
		return false;

	rates.tiny_base = static_cast<std::int32_t>(tiny);
	rates.shany_base = static_cast<std::int32_t>(shany);
	rates.ailyn_base = static_cast<std::int32_t>(ailyn);
	rates.agatha_base = static_cast<std::int32_t>(agatha);

	if (!detail::GetIntArray(*composition, "ehre", kEhreSlots, 0, 100, pack,
			file, "composition", rates.ehre.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*composition, "odin", kOdinSlots, 0, 100, pack,
			file, "composition", rates.odin.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*composition, "item_sanc", kItemSancSlots, 0, 100,
			pack, file, "composition", rates.item_sanc.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*composition, "item_sanc_minus",
			kItemSancMinusSlots, 0, 100, pack, file, "composition",
			rates.item_sanc_minus.data(), diagnostic))
		return false;

	if (!detail::GetIntArray(*composition, "anvil_chance", kAnvilSlots, 0, 100,
			pack, file, "composition", rates.anvil_chance.data(), diagnostic))
		return false;

	snapshot->rates = rates;
	snapshot->has_rates = true;
	return true;
}

bool ParseInitItems(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "init_items";

	if (!detail::CheckKeys(root, { "item" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "item", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	if (static_cast<std::int32_t>(records->size()) > kMaxInitItems)
	{
		return detail::Fail(diagnostic, pack, file, std::string(), "item",
			"too many initial items; the table holds at most "
				+ std::to_string(kMaxInitItems),
			"0-" + std::to_string(kMaxInitItems) + " records");
	}

	std::vector<InitItemEntry> parsed;
	std::set<std::int32_t> ordinals;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "item[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "item",
				"expected a table");
		}

		if (!detail::CheckKeys(*table,
				{ "ordinal", "index", "x", "y", "rotate" }, pack, file, record,
				diagnostic))
			return false;

		std::int64_t ordinal = 0;
		std::int64_t index = 0;
		std::int64_t x = 0;
		std::int64_t y = 0;
		std::int64_t rotate = 0;

		if (!detail::GetInt(*table, "ordinal", 0, kMaxInitItems - 1, true,
				pack, file, record, &ordinal, diagnostic))
			return false;

		if (!detail::GetInt(*table, "index", 0, kMaxItemIndex, true, pack,
				file, record, &index, diagnostic))
			return false;

		if (!detail::GetInt(*table, "x", 0, 32767, true, pack, file, record,
				&x, diagnostic))
			return false;

		if (!detail::GetInt(*table, "y", 0, 32767, true, pack, file, record,
				&y, diagnostic))
			return false;

		if (!detail::GetInt(*table, "rotate", 0, 3, true, pack, file, record,
				&rotate, diagnostic))
			return false;

		if (!ordinals.insert(static_cast<std::int32_t>(ordinal)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "ordinal",
				"duplicate init item ordinal "
					+ std::to_string(ordinal));
		}

		InitItemEntry entry;
		entry.ordinal = static_cast<std::int32_t>(ordinal);
		entry.index = static_cast<std::int32_t>(index);
		entry.x = static_cast<std::int32_t>(x);
		entry.y = static_cast<std::int32_t>(y);
		entry.rotate = static_cast<std::int32_t>(rotate);
		parsed.push_back(entry);
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const InitItemEntry &left, const InitItemEntry &right)
		{
			return left.ordinal < right.ordinal;
		});

	snapshot->init_items = std::move(parsed);
	snapshot->has_init_items = true;
	return true;
}

bool ParseItemSpec(const toml::table &table, const std::string &pack,
	const std::string &file, const std::string &record, ItemSpec *item,
	Diagnostic *diagnostic)
{
	if (!detail::CheckKeys(table, { "index", "effects" }, pack, file, record,
			diagnostic))
		return false;

	std::int64_t index = 0;

	if (!detail::GetInt(table, "index", 0, kMaxItemIndex, true, pack, file,
			record, &index, diagnostic))
		return false;

	item->index = static_cast<std::int32_t>(index);

	const toml::node *node = table.get("effects");

	if (node == nullptr)
		return true;

	const toml::array *effects = node->as_array();

	if (effects == nullptr)
	{
		return detail::Fail(diagnostic, pack, file, record, "effects",
			"expected an array of effect pairs");
	}

	if (effects->size() > static_cast<std::size_t>(kItemEffects))
	{
		return detail::Fail(diagnostic, pack, file, record, "effects",
			"found " + std::to_string(effects->size())
				+ " effects; expected at most "
				+ std::to_string(kItemEffects),
			"0-" + std::to_string(kItemEffects) + " pairs");
	}

	for (std::size_t i = 0; i < effects->size(); ++i)
	{
		const toml::array *pair = (*effects)[i].as_array();
		const std::string field = "effects[" + std::to_string(i) + "]";

		if (pair == nullptr || pair->size() != 2)
		{
			return detail::Fail(diagnostic, pack, file, record, field,
				"expected an [effect, value] pair");
		}

		for (std::size_t part = 0; part < 2; ++part)
		{
			const std::optional<std::int64_t> value =
				(*pair)[part].value<std::int64_t>();

			if (!value || *value < 0 || *value > 255)
			{
				return detail::Fail(diagnostic, pack, file, record, field,
					"effect and value must be in 0-255");
			}

			if (part == 0)
				item->effects[i].effect = static_cast<std::int32_t>(*value);
			else
				item->effects[i].value = static_cast<std::int32_t>(*value);
		}
	}

	return true;
}

bool ParseLevelItems(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "level_items";

	if (!detail::CheckKeys(root, { "level_item" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "level_item", true,
		pack, file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<LevelItemEntry> parsed;
	std::set<std::tuple<int, int, int>> keys;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "level_item[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "level_item",
				"expected a table");
		}

		if (!detail::CheckKeys(*table,
				{ "class", "build", "level", "item" }, pack, file, record,
				diagnostic))
			return false;

		std::int64_t cls = 0;
		std::int64_t build = 0;
		std::int64_t level = 0;

		if (!detail::GetInt(*table, "class", 0, kLevelClasses, true, pack, file,
				record, &cls, diagnostic, "0-4 (4 = all classes)"))
			return false;

		if (!detail::GetInt(*table, "build", 0, kLevelBuilds, true, pack, file,
				record, &build, diagnostic, "0-4 (4 = all builds)"))
			return false;

		if (!detail::GetInt(*table, "level", 0, kMaxLevel, true, pack, file,
				record, &level, diagnostic))
			return false;

		const toml::node *itemNode = table->get("item");

		if (itemNode == nullptr || itemNode->as_table() == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "item",
				"missing required item table");
		}

		LevelItemEntry entry;
		entry.cls = static_cast<std::int32_t>(cls);
		entry.build = static_cast<std::int32_t>(build);
		entry.level = static_cast<std::int32_t>(level);

		if (!ParseItemSpec(*itemNode->as_table(), pack, file,
				record + ".item", &entry.item, diagnostic))
			return false;

		const auto key = std::make_tuple(entry.cls, entry.build, entry.level);

		if (!keys.insert(key).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "level",
				"duplicate level item key " + std::to_string(entry.cls) + " "
					+ std::to_string(entry.build) + " "
					+ std::to_string(entry.level));
		}

		parsed.push_back(entry);
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const LevelItemEntry &left, const LevelItemEntry &right)
		{
			return std::tie(left.cls, left.build, left.level)
				< std::tie(right.cls, right.build, right.level);
		});

	snapshot->level_items = std::move(parsed);
	snapshot->has_level_items = true;
	return true;
}

bool ParseCastleQuests(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "castle_quests";

	if (!detail::CheckKeys(root, { "quest" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "quest", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	if (static_cast<std::int32_t>(records->size()) > kMaxCastleQuests)
	{
		return detail::Fail(diagnostic, pack, file, std::string(), "quest",
			"too many castle quests; the table holds at most "
				+ std::to_string(kMaxCastleQuests),
			"0-" + std::to_string(kMaxCastleQuests) + " records");
	}

	std::vector<CastleQuestEntry> parsed;
	std::set<std::int32_t> ids;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "quest[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "quest",
				"expected a table");
		}

		if (!detail::CheckKeys(*table,
				{ "id", "mob_initial", "mob_end", "boss", "exp_prize",
					"party_prize", "quest_time", "coin_prize", "prizes" },
				pack, file, record, diagnostic))
			return false;

		std::int64_t id = 0;
		std::int64_t mobInitial = 0;
		std::int64_t mobEnd = 0;
		std::int64_t questTime = 0;
		std::int64_t coinPrize = 0;
		bool partyPrize = false;

		if (!detail::GetInt(*table, "id", 0, kMaxCastleQuests - 1, true, pack,
				file, record, &id, diagnostic))
			return false;

		if (!ids.insert(static_cast<std::int32_t>(id)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "id",
				"duplicate castle quest id " + std::to_string(id));
		}

		if (!detail::GetInt(*table, "mob_initial", 0, kMaxMobIndex, false, pack,
				file, record, &mobInitial, diagnostic))
			return false;

		if (!detail::GetInt(*table, "mob_end", 0, kMaxMobIndex, false, pack,
				file, record, &mobEnd, diagnostic))
			return false;

		if (!detail::GetInt(*table, "quest_time", 0, 1000000, false, pack,
				file, record, &questTime, diagnostic))
			return false;

		if (!detail::GetInt(*table, "coin_prize", 0, 2000000000, false, pack,
				file, record, &coinPrize, diagnostic))
			return false;

		if (!detail::GetBool(*table, "party_prize", true, &partyPrize, pack,
				file, record, diagnostic))
			return false;

		CastleQuestEntry entry;
		entry.id = static_cast<std::int32_t>(id);
		entry.mob_initial = static_cast<std::int32_t>(mobInitial);
		entry.mob_end = static_cast<std::int32_t>(mobEnd);
		entry.quest_time = static_cast<std::int32_t>(questTime);
		entry.coin_prize = static_cast<std::int32_t>(coinPrize);
		entry.party_prize = partyPrize;

		const toml::node *bossNode = table->get("boss");

		if (bossNode != nullptr)
		{
			if (!detail::GetIntArray(*table, "boss", 2, 0, kMaxMobIndex, pack,
					file, record, entry.boss.data(), diagnostic))
				return false;
		}

		if (!detail::GetIntArray(*table, "exp_prize", kCastleExpSlots, 0,
				2000000000, pack, file, record, entry.exp_prize.data(),
				diagnostic))
			return false;

		const toml::node *prizesNode = table->get("prizes");

		if (prizesNode != nullptr)
		{
			const toml::array *prizes = prizesNode->as_array();

			if (prizes == nullptr)
			{
				return detail::Fail(diagnostic, pack, file, record, "prizes",
					"expected an array of prize tables");
			}

			std::set<std::int32_t> slots;

			for (std::size_t p = 0; p < prizes->size(); ++p)
			{
				const toml::table *prizeTable = (*prizes)[p].as_table();
				const std::string field = "prizes[" + std::to_string(p) + "]";

				if (prizeTable == nullptr)
				{
					return detail::Fail(diagnostic, pack, file, record, field,
						"expected a table");
				}

				if (!detail::CheckKeys(*prizeTable, { "slot", "item" }, pack,
						file, record + "." + field, diagnostic))
					return false;

				std::int64_t slot = 0;

				if (!detail::GetInt(*prizeTable, "slot", 0,
						kMaxPrizeSlots - 1, true, pack, file,
						record + "." + field, &slot, diagnostic))
					return false;

				if (!slots.insert(static_cast<std::int32_t>(slot)).second)
				{
					return detail::Fail(diagnostic, pack, file, record, field,
						"duplicate prize slot " + std::to_string(slot));
				}

				const toml::node *itemNode = prizeTable->get("item");

				if (itemNode == nullptr || itemNode->as_table() == nullptr)
				{
					return detail::Fail(diagnostic, pack, file,
						record + "." + field, "item",
						"missing required item table");
				}

				CastlePrize prize;
				prize.slot = static_cast<std::int32_t>(slot);

				if (!ParseItemSpec(*itemNode->as_table(), pack, file,
						record + "." + field + ".item", &prize.item,
						diagnostic))
					return false;

				entry.prizes.push_back(prize);
			}

			std::sort(entry.prizes.begin(), entry.prizes.end(),
				[](const CastlePrize &left, const CastlePrize &right)
				{
					return left.slot < right.slot;
				});
		}

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const CastleQuestEntry &left, const CastleQuestEntry &right)
		{
			return left.id < right.id;
		});

	snapshot->castle_quests = std::move(parsed);
	snapshot->has_castle_quests = true;
	return true;
}

} // namespace

bool ParsePackText(PackId id, const std::string &text,
	const std::string &file, Snapshot *snapshot, Diagnostic *diagnostic)
{
	toml::table root;

	try
	{
		root = toml::parse(text, file);
	}
	catch (const toml::parse_error &error)
	{
		detail::Fail(diagnostic, PackIdName(id), file, std::string(),
			"pack", std::string(error.description()));
		return false;
	}

	switch (id)
	{
	case PackId::Effects:
		return ParseEffects(root, snapshot, file, diagnostic);

	case PackId::Rates:
		return ParseRates(root, snapshot, file, diagnostic);

	case PackId::Guilds:
		return ParseGuilds(root, snapshot, file, diagnostic);

	case PackId::InitItems:
		return ParseInitItems(root, snapshot, file, diagnostic);

	case PackId::LevelItems:
		return ParseLevelItems(root, snapshot, file, diagnostic);

	case PackId::CastleQuests:
		return ParseCastleQuests(root, snapshot, file, diagnostic);

	case PackId::Unknown:
		break;
	}

	return detail::Fail(diagnostic, PackIdName(id), file, std::string(),
		"pack", "unsupported pack id");
}

std::int32_t RecordCount(PackId id, const Snapshot &snapshot)
{
	switch (id)
	{
	case PackId::Effects:
		return static_cast<std::int32_t>(snapshot.effects.size());

	case PackId::Rates:
		// One rates table; the manifest records whether it was deployed.
		return 1;

	case PackId::Guilds:
		return static_cast<std::int32_t>(snapshot.guilds.size());

	case PackId::InitItems:
		return static_cast<std::int32_t>(snapshot.init_items.size());

	case PackId::LevelItems:
		return static_cast<std::int32_t>(snapshot.level_items.size());

	case PackId::CastleQuests:
		return static_cast<std::int32_t>(snapshot.castle_quests.size());

	case PackId::Unknown:
		break;
	}

	return 0;
}

} // namespace content
