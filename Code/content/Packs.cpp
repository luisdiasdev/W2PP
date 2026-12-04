#include "Packs.h"

#include "Sha256.h"
#include "Toml.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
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

		if (!detail::GetByteString(*table, "name", true, &name, pack, file,
				record, diagnostic))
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

const toml::table *GetTable(const toml::table &table, const char *name,
	const std::string &pack, const std::string &file, Diagnostic *diagnostic)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
	{
		detail::Fail(diagnostic, pack, file, std::string(), name,
			"missing required table");
		return nullptr;
	}

	const toml::table *child = node->as_table();

	if (child == nullptr)
	{
		detail::Fail(diagnostic, pack, file, std::string(), name,
			"expected a table");
		return nullptr;
	}

	return child;
}

bool SafeSidecarPath(const std::string &name)
{
	if (name.empty())
		return false;

	const std::filesystem::path path(name);

	if (path.is_absolute() || path.has_root_path())
		return false;

	for (const std::filesystem::path &part : path)
	{
		if (part == "..")
			return false;
	}

	return true;
}

bool ReadMapSidecar(const toml::table &table, const char *record,
	const std::string &manifestFile, const std::filesystem::path &root,
	std::int32_t expectedSize, MapSidecar *sidecar, Diagnostic *diagnostic)
{
	const std::string pack = "maps";

	if (!detail::CheckKeys(table, { "file", "size", "sha256" }, pack,
			manifestFile, record, diagnostic))
		return false;

	std::string file;
	std::int64_t declared = 0;
	std::string sha256;

	if (!detail::GetString(table, "file", true, &file, pack, manifestFile,
			record, diagnostic))
		return false;

	if (!SafeSidecarPath(file))
	{
		return detail::Fail(diagnostic, pack, manifestFile, record, "file",
			"must be a relative path below the pack root");
	}

	if (!detail::GetInt(table, "size", 0, 2147483647, true, pack,
			manifestFile, record, &declared, diagnostic))
		return false;

	if (declared != expectedSize)
	{
		return detail::Fail(diagnostic, pack, manifestFile, record, "size",
			"declared size " + std::to_string(declared) + "; expected "
				+ std::to_string(expectedSize),
			std::to_string(expectedSize));
	}

	if (!detail::GetString(table, "sha256", true, &sha256, pack, manifestFile,
			record, diagnostic))
		return false;

	if (!detail::IsHexSha256(sha256))
	{
		return detail::Fail(diagnostic, pack, manifestFile, record, "sha256",
			"expected a 64-character SHA-256 hex digest");
	}

	const std::filesystem::path path
		= (root / std::filesystem::path(file)).lexically_normal();
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
	{
		return detail::Fail(diagnostic, pack, path.string(), record, "file",
			"cannot open the sidecar; expected "
				+ std::to_string(expectedSize) + " bytes");
	}

	stream.seekg(0, std::ios::end);
	const std::streamoff actual = stream.tellg();

	if (actual < 0 || actual != declared)
	{
		return detail::Fail(diagnostic, pack, path.string(), record, "size",
			"sidecar is " + std::to_string(actual) + " bytes; expected "
				+ std::to_string(declared),
			std::to_string(declared) + " bytes");
	}

	stream.seekg(0, std::ios::beg);
	std::vector<unsigned char> bytes(static_cast<std::size_t>(actual));

	if (!bytes.empty())
	{
		stream.read(reinterpret_cast<char *>(bytes.data()),
			static_cast<std::streamsize>(actual));
	}

	if (!stream)
	{
		return detail::Fail(diagnostic, pack, path.string(), record, "file",
			"cannot read the sidecar");
	}

	const std::string actualHash = Sha256Hex(bytes.data(), bytes.size());

	if (actualHash != sha256)
	{
		return detail::Fail(diagnostic, pack, path.string(), record, "sha256",
			"hash mismatch: expected " + sha256 + ", actual " + actualHash);
	}

	sidecar->file = file;
	sidecar->size = static_cast<std::int32_t>(declared);
	sidecar->sha256 = sha256;
	sidecar->bytes = std::move(bytes);
	return true;
}

bool ParseMaps(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "maps";

	if (!detail::CheckKeys(root, { "heightmap", "attribute_map" }, pack, file,
			std::string(), diagnostic))
		return false;

	const toml::table *heightmap = GetTable(root, "heightmap", pack, file,
		diagnostic);

	if (heightmap == nullptr)
		return false;

	const toml::table *attributeMap = GetTable(root, "attribute_map", pack, file,
		diagnostic);

	if (attributeMap == nullptr)
		return false;

	MapData maps;
	const std::filesystem::path rootDir
		= std::filesystem::path(file).parent_path();

	if (!ReadMapSidecar(*heightmap, "heightmap", file, rootDir,
			kHeightmapBytes, &maps.heightmap, diagnostic))
		return false;

	if (!ReadMapSidecar(*attributeMap, "attribute_map", file, rootDir,
			kAttributeMapBytes, &maps.attribute_map, diagnostic))
		return false;

	snapshot->maps = std::move(maps);
	snapshot->has_maps = true;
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

			std::string decoded;
			std::string error;

			if (!DecodeByteString(*name, &decoded, &error))
			{
				return detail::Fail(diagnostic, pack, file, record,
					"names[" + std::to_string(n) + "]", error);
			}

			if (n == 0 && decoded.empty())
			{
				return detail::Fail(diagnostic, pack, file, record,
					"names[0]", "the server-side name must not be empty");
			}

			if (static_cast<std::int32_t>(decoded.size()) > kGuildNameLength - 1)
			{
				return detail::Fail(diagnostic, pack, file, record,
					"names[" + std::to_string(n) + "]",
					"client-facing guild name is too long",
					"up to " + std::to_string(kGuildNameLength - 1)
						+ " bytes");
			}

			entry.names[n] = decoded;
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

bool ParseItems(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "items";

	if (!detail::CheckKeys(root, { "item" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "item", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	if (static_cast<std::int32_t>(records->size()) > kMaxItemIndex + 1)
	{
		return detail::Fail(diagnostic, pack, file, std::string(), "item",
			"too many item records; the table holds at most "
				+ std::to_string(kMaxItemIndex + 1),
			"0-" + std::to_string(kMaxItemIndex) + " records");
	}

	std::vector<ItemEntry> parsed;
	std::set<std::int32_t> indices;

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
				{ "index", "name", "mesh", "texture", "visual_effect", "req",
					"effects", "price", "unique", "pos", "extra", "grade" },
				pack, file, record, diagnostic))
			return false;

		std::int64_t index = 0;

		if (!detail::GetInt(*table, "index", 0, kMaxItemIndex, true, pack,
				file, record, &index, diagnostic))
			return false;

		if (!indices.insert(static_cast<std::int32_t>(index)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "index",
				"duplicate item index " + std::to_string(index));
		}

		ItemEntry entry;
		entry.index = static_cast<std::int32_t>(index);

		if (!detail::GetByteString(*table, "name", true, &entry.name, pack,
				file, record, diagnostic))
			return false;

		if (entry.name.empty())
		{
			return detail::Fail(diagnostic, pack, file, record, "name",
				"must not be empty");
		}

		if (static_cast<std::int32_t>(entry.name.size()) >= kItemNameLength)
		{
			return detail::Fail(diagnostic, pack, file, record, "name",
				"name is too long; the table holds at most "
					+ std::to_string(kItemNameLength - 1) + " bytes",
				"up to " + std::to_string(kItemNameLength - 1) + " bytes");
		}

		std::int64_t mesh = 0;
		std::int64_t texture = 0;
		std::int64_t visual = 0;
		std::int64_t price = 0;
		std::int64_t unique = 0;
		std::int64_t pos = 0;
		std::int64_t extra = 0;
		std::int64_t grade = 0;

		if (!detail::GetInt(*table, "mesh", -32768, 32767, true, pack, file,
				record, &mesh, diagnostic)
			|| !detail::GetInt(*table, "texture", -32768, 32767, true, pack,
				file, record, &texture, diagnostic)
			|| !detail::GetInt(*table, "visual_effect", -32768, 32767, false,
				pack, file, record, &visual, diagnostic)
			|| !detail::GetIntArray(*table, "req", kItemRequirements, -32768,
				32767, pack, file, record, entry.req.data(), diagnostic)
			|| !detail::GetInt(*table, "price", 0, 2000000000, true, pack,
				file, record, &price, diagnostic)
			|| !detail::GetInt(*table, "unique", -32768, 32767, true, pack,
				file, record, &unique, diagnostic)
			|| !detail::GetInt(*table, "pos", -32768, 32767, true, pack, file,
				record, &pos, diagnostic)
			|| !detail::GetInt(*table, "extra", -32768, 32767, true, pack,
				file, record, &extra, diagnostic)
			|| !detail::GetInt(*table, "grade", -32768, 32767, true, pack,
				file, record, &grade, diagnostic))
			return false;

		entry.mesh = static_cast<std::int32_t>(mesh);
		entry.texture = static_cast<std::int32_t>(texture);
		entry.visual_effect = static_cast<std::int32_t>(visual);
		entry.price = static_cast<std::int32_t>(price);
		entry.unique = static_cast<std::int32_t>(unique);
		entry.pos = static_cast<std::int32_t>(pos);
		entry.extra = static_cast<std::int32_t>(extra);
		entry.grade = static_cast<std::int32_t>(grade);

		const toml::node *effectsNode = table->get("effects");

		if (effectsNode != nullptr)
		{
			const toml::array *effects = effectsNode->as_array();

			if (effects == nullptr)
			{
				return detail::Fail(diagnostic, pack, file, record, "effects",
					"expected an array of effect pairs");
			}

			if (static_cast<std::int32_t>(effects->size())
				> kMaxStaticEffects)
			{
				return detail::Fail(diagnostic, pack, file, record, "effects",
					"found " + std::to_string(effects->size())
						+ " effects; expected at most "
						+ std::to_string(kMaxStaticEffects),
					"0-" + std::to_string(kMaxStaticEffects) + " pairs");
			}

			for (std::size_t e = 0; e < effects->size(); ++e)
			{
				const toml::array *pair = (*effects)[e].as_array();
				const std::string field = "effects[" + std::to_string(e) + "]";

				if (pair == nullptr || pair->size() != 2)
				{
					return detail::Fail(diagnostic, pack, file, record, field,
						"expected an [effect, value] pair");
				}

				const std::optional<std::int64_t> effect =
					(*pair)[0].value<std::int64_t>();
				const std::optional<std::int64_t> value =
					(*pair)[1].value<std::int64_t>();

				if (!effect || !value || *effect < 0
					|| *effect > kMaxEffectIndex - 1 || *value < 0
					|| *value > 32767)
				{
					return detail::Fail(diagnostic, pack, file, record, field,
						"effect must be in 0-"
							+ std::to_string(kMaxEffectIndex - 1)
							+ " and value in 0-32767");
				}

				entry.effects[e].effect = static_cast<std::int32_t>(*effect);
				entry.effects[e].value = static_cast<std::int32_t>(*value);
			}
		}

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const ItemEntry &left, const ItemEntry &right)
		{
			return left.index < right.index;
		});

	snapshot->items = std::move(parsed);
	snapshot->has_items = true;
	return true;
}

bool ParseSkills(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "skills";

	if (!detail::CheckKeys(root, { "skill" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "skill", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	if (static_cast<std::int32_t>(records->size()) > kMaxSkillIndex + 1)
	{
		return detail::Fail(diagnostic, pack, file, std::string(), "skill",
			"too many skill records; the table holds at most "
				+ std::to_string(kMaxSkillIndex + 1),
			"0-" + std::to_string(kMaxSkillIndex) + " records");
	}

	std::vector<SkillEntry> parsed;
	std::set<std::int32_t> indices;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "skill[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "skill",
				"expected a table");
		}

		if (!detail::CheckKeys(*table,
				{ "index", "skill_point", "target_type", "mana", "delay",
					"range", "instance_type", "instance_value", "tick_type",
					"tick_value", "affect_type", "affect_value", "affect_time",
					"action", "instance_attribute", "tick_attribute",
					"aggressive", "max_target", "party", "affect_resist",
					"passive" },
				pack, file, record, diagnostic))
			return false;

		SkillEntry entry;
		std::int64_t index = 0;

		if (!detail::GetInt(*table, "index", 0, kMaxSkillIndex, true, pack,
				file, record, &index, diagnostic))
			return false;

		if (!indices.insert(static_cast<std::int32_t>(index)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "index",
				"duplicate skill index " + std::to_string(index));
		}

		entry.index = static_cast<std::int32_t>(index);

		const struct
		{
			const char *name;
			std::int32_t *field;
		} integers[] =
		{
			{ "skill_point", &entry.skill_point },
			{ "target_type", &entry.target_type },
			{ "mana", &entry.mana },
			{ "delay", &entry.delay },
			{ "range", &entry.range },
			{ "instance_type", &entry.instance_type },
			{ "instance_value", &entry.instance_value },
			{ "tick_type", &entry.tick_type },
			{ "tick_value", &entry.tick_value },
			{ "affect_type", &entry.affect_type },
			{ "affect_value", &entry.affect_value },
			{ "affect_time", &entry.affect_time },
			{ "instance_attribute", &entry.instance_attribute },
			{ "tick_attribute", &entry.tick_attribute },
			{ "aggressive", &entry.aggressive },
			{ "max_target", &entry.max_target },
			{ "party", &entry.party },
			{ "affect_resist", &entry.affect_resist },
			{ "passive", &entry.passive }
		};

		for (const auto &integer : integers)
		{
			std::int64_t value = 0;

			if (!detail::GetInt(*table, integer.name, 0, 2000000000, true,
					pack, file, record, &value, diagnostic))
				return false;

			*integer.field = static_cast<std::int32_t>(value);
		}

		if (!detail::GetIntArray(*table, "action", kSkillActions, 0, 255, pack,
				file, record, entry.action.data(), diagnostic))
			return false;

		parsed.push_back(entry);
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const SkillEntry &left, const SkillEntry &right)
		{
			return left.index < right.index;
		});

	snapshot->skills = std::move(parsed);
	snapshot->has_skills = true;
	return true;
}

bool ParseMessages(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "messages";

	if (!detail::CheckKeys(root, { "message" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "message", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<MessageEntry> parsed;
	std::set<std::int32_t> ids;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "message[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "message",
				"expected a table");
		}

		if (!detail::CheckKeys(*table, { "id", "text" }, pack, file, record,
				diagnostic))
			return false;

		MessageEntry entry;
		std::int64_t id = 0;

		if (!detail::GetInt(*table, "id", 1, kMaxMessageIndex, true, pack,
				file, record, &id, diagnostic))
			return false;

		if (!ids.insert(static_cast<std::int32_t>(id)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "id",
				"duplicate message id " + std::to_string(id));
		}

		entry.id = static_cast<std::int32_t>(id);

		if (!detail::GetByteString(*table, "text", true, &entry.text, pack,
				file, record, diagnostic))
			return false;

		if (static_cast<std::int32_t>(entry.text.size()) >= kMessageLength)
		{
			return detail::Fail(diagnostic, pack, file, record, "text",
				"text is too long; the table holds at most "
					+ std::to_string(kMessageLength - 1) + " bytes",
				"up to " + std::to_string(kMessageLength - 1) + " bytes");
		}

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const MessageEntry &left, const MessageEntry &right)
		{
			return left.id < right.id;
		});

	snapshot->messages = std::move(parsed);
	snapshot->has_messages = true;
	return true;
}

bool ParseMobNames(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "mob_names";

	if (!detail::CheckKeys(root, { "mob_name" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "mob_name", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<MobNameEntry> parsed;
	std::set<std::int32_t> ids;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "mob_name[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "mob_name",
				"expected a table");
		}

		if (!detail::CheckKeys(*table, { "id", "name", "display" }, pack, file,
				record, diagnostic))
			return false;

		MobNameEntry entry;
		std::int64_t id = 0;

		if (!detail::GetInt(*table, "id", 0, kMaxMobNames - 1, true, pack,
				file, record, &id, diagnostic))
			return false;

		if (!ids.insert(static_cast<std::int32_t>(id)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "id",
				"duplicate mob-name id " + std::to_string(id));
		}

		entry.id = static_cast<std::int32_t>(id);

		if (!detail::GetByteString(*table, "name", true, &entry.name, pack,
				file, record, diagnostic)
			|| !detail::GetByteString(*table, "display", true, &entry.display,
				pack, file, record, diagnostic))
			return false;

		for (const std::string *value : { &entry.name, &entry.display })
		{
			const char *field = value == &entry.name ? "name" : "display";

			if (value->empty())
			{
				return detail::Fail(diagnostic, pack, file, record, field,
					"must not be empty");
			}

			if (static_cast<std::int32_t>(value->size()) >= kMobNameLength)
			{
				return detail::Fail(diagnostic, pack, file, record, field,
					"text is too long; the table holds at most "
						+ std::to_string(kMobNameLength - 1) + " bytes",
					"up to " + std::to_string(kMobNameLength - 1)
						+ " bytes");
			}
		}

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const MobNameEntry &left, const MobNameEntry &right)
		{
			return left.id < right.id;
		});

	snapshot->mob_names = std::move(parsed);
	snapshot->has_mob_names = true;
	return true;
}

bool ParseMobScore(const toml::table &table, MobScore *score,
	const std::string &pack, const std::string &file,
	const std::string &record, Diagnostic *diagnostic)
{
	if (!detail::CheckKeys(table,
			{ "level", "ac", "damage", "merchant", "attack_run",
				"direction", "chaos_rate", "max_hp", "max_mp", "hp", "mp",
				"str", "int", "dex", "con", "special" },
			pack, file, record, diagnostic))
		return false;

	const std::int32_t intMin = (-2147483647 - 1);
	const std::int32_t intMax = 2147483647;

	struct IntField
	{
		const char *name;
		std::int64_t minimum;
		std::int64_t maximum;
		std::int32_t *target;
	};

	const IntField fields[] =
	{
		{ "level", intMin, intMax, &score->level },
		{ "ac", intMin, intMax, &score->ac },
		{ "damage", intMin, intMax, &score->damage },
		{ "merchant", 0, 255, &score->merchant },
		{ "attack_run", 0, 255, &score->attack_run },
		{ "direction", 0, 255, &score->direction },
		{ "chaos_rate", 0, 255, &score->chaos_rate },
		{ "max_hp", intMin, intMax, &score->max_hp },
		{ "max_mp", intMin, intMax, &score->max_mp },
		{ "hp", intMin, intMax, &score->hp },
		{ "mp", intMin, intMax, &score->mp },
		{ "str", -32768, 32767, &score->str },
		{ "int", -32768, 32767, &score->int_ },
		{ "dex", -32768, 32767, &score->dex },
		{ "con", -32768, 32767, &score->con }
	};

	for (const IntField &field : fields)
	{
		std::int64_t value = field.target == nullptr ? 0 : *field.target;

		if (!detail::GetInt(table, field.name, field.minimum, field.maximum,
				false, pack, file, record, &value, diagnostic))
			return false;

		*field.target = static_cast<std::int32_t>(value);
	}

	const toml::array *special = detail::GetArray(table, "special", false,
		pack, file, record, diagnostic);

	if (special != nullptr)
	{
		if (special->size() != score->special.size())
		{
			return detail::Fail(diagnostic, pack, file, record, "special",
				"found " + std::to_string(special->size())
					+ " values; expected 4", "4 values in -32768-32767");
		}

		for (std::size_t i = 0; i < special->size(); ++i)
		{
			const std::optional<std::int64_t> value =
				(*special)[i].value<std::int64_t>();

			if (!value || *value < -32768 || *value > 32767)
			{
				return detail::Fail(diagnostic, pack, file, record,
					"special[" + std::to_string(i) + "]",
					"value is outside the accepted range",
					"-32768-32767");
			}

			score->special[i] = static_cast<std::int32_t>(*value);
		}
	}

	return true;
}

bool ParseMobItems(const toml::table &table, const char *key,
	std::int32_t maxSlots, std::vector<MobItem> *items,
	const std::string &pack, const std::string &file,
	const std::string &record, Diagnostic *diagnostic)
{
	const toml::array *slots = detail::GetArray(table, key, false, pack, file,
		record, diagnostic);

	if (slots == nullptr)
	{
		if (table.get(key) != nullptr)
			return false;

		return true;
	}

	std::set<std::int32_t> seen;

	for (std::size_t i = 0; i < slots->size(); ++i)
	{
		const toml::table *entry = (*slots)[i].as_table();
		const std::string slotRecord = record + "." + key + "["
			+ std::to_string(i) + "]";

		if (entry == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, slotRecord, key,
				"expected a table");
		}

		if (!detail::CheckKeys(*entry, { "slot", "item" }, pack, file,
				slotRecord, diagnostic))
			return false;

		std::int64_t slot = 0;

		if (!detail::GetInt(*entry, "slot", 0, maxSlots - 1, true, pack, file,
				slotRecord, &slot, diagnostic))
			return false;

		if (!seen.insert(static_cast<std::int32_t>(slot)).second)
		{
			return detail::Fail(diagnostic, pack, file, slotRecord, "slot",
				"duplicate slot " + std::to_string(slot));
		}

		const toml::array *item = detail::GetArray(*entry, "item", true, pack,
			file, slotRecord, diagnostic);

		if (item == nullptr)
			return false;

		if (item->size() != 7)
		{
			return detail::Fail(diagnostic, pack, file, slotRecord, "item",
				"found " + std::to_string(item->size())
					+ " values; expected 7",
				"[index, e0, v0, e1, v1, e2, v2]");
		}

		std::array<std::int64_t, 7> values{};

		for (std::size_t v = 0; v < values.size(); ++v)
		{
			const std::optional<std::int64_t> value =
				(*item)[v].value<std::int64_t>();

			if (!value)
			{
				return detail::Fail(diagnostic, pack, file, slotRecord,
					"item[" + std::to_string(v) + "]",
					"expected an integer");
			}

			values[v] = *value;
		}

		if (values[0] < 0 || values[0] > kMaxItemIndex)
		{
			return detail::Fail(diagnostic, pack, file, slotRecord,
				"item[0]", "item index is outside the accepted range",
				"0-" + std::to_string(kMaxItemIndex));
		}

		for (std::size_t e = 1; e < values.size(); ++e)
		{
			if (values[e] < 0 || values[e] > 255)
			{
				return detail::Fail(diagnostic, pack, file, slotRecord,
					"item[" + std::to_string(e) + "]",
					"value is outside the accepted byte range", "0-255");
			}
		}

		MobItem parsed;
		parsed.slot = static_cast<std::int32_t>(slot);
		parsed.index = static_cast<std::int32_t>(values[0]);

		for (std::size_t e = 0; e < parsed.effects.size(); ++e)
		{
			parsed.effects[e].effect = static_cast<std::int32_t>(
				values[1 + e * 2]);
			parsed.effects[e].value = static_cast<std::int32_t>(
				values[2 + e * 2]);
		}

		items->push_back(parsed);
	}

	std::sort(items->begin(), items->end(),
		[](const MobItem &left, const MobItem &right)
		{
			return left.slot < right.slot;
		});

	return true;
}

bool ParseMobSpec(const toml::table &table, bool requireName,
	MobSpec *spec, const std::string &pack, const std::string &file,
	const std::string &record, Diagnostic *diagnostic)
{
	if (!detail::CheckKeys(table,
			{ "name", "mob_name", "clan", "merchant", "guild", "class",
				"rsv", "quest", "coin", "exp", "spx", "spy", "score",
				"equip", "carry", "learned_skill", "magic", "score_bonus",
				"special_bonus", "skill_bonus", "critical", "save_mana",
				"skill_bar", "guild_level", "regen_hp", "regen_mp",
				"resist" },
			pack, file, record, diagnostic))
		return false;

	if (!detail::GetByteString(table, "name", false, &spec->name, pack, file,
			record, diagnostic)
		|| !detail::GetByteString(table, "mob_name", false, &spec->mob_name,
			pack, file, record, diagnostic))
		return false;

	for (const std::string *value : { &spec->name, &spec->mob_name })
	{
		const char *field = value == &spec->name ? "name" : "mob_name";

		if (table.get(field) == nullptr)
			continue;

		if (value->empty())
		{
			return detail::Fail(diagnostic, pack, file, record, field,
				"must not be empty");
		}

		if (static_cast<std::int32_t>(value->size()) >= kMobNameLength)
		{
			return detail::Fail(diagnostic, pack, file, record, field,
				"name is too long; the legacy field holds at most "
					+ std::to_string(kMobNameLength - 1) + " bytes",
				"up to " + std::to_string(kMobNameLength - 1) + " bytes");
		}
	}

	if (requireName && spec->name.empty())
	{
		return detail::Fail(diagnostic, pack, file, record, "name",
			"missing required field");
	}

	struct IntField
	{
		const char *name;
		std::int64_t minimum;
		std::int64_t maximum;
		std::int32_t *target;
	};

	const IntField fields[] =
	{
		{ "clan", -128, 127, &spec->clan },
		{ "merchant", 0, 255, &spec->merchant },
		{ "guild", 0, 65535, &spec->guild },
		{ "class", 0, 255, &spec->mob_class },
		{ "rsv", 0, 65535, &spec->rsv },
		{ "quest", 0, 255, &spec->quest },
		{ "coin", (-2147483647 - 1), 2147483647, &spec->coin },
		{ "spx", -32768, 32767, &spec->spx },
		{ "spy", -32768, 32767, &spec->spy },
		{ "score_bonus", 0, 65535, &spec->score_bonus },
		{ "special_bonus", 0, 65535, &spec->special_bonus },
		{ "skill_bonus", 0, 65535, &spec->skill_bonus },
		{ "critical", 0, 255, &spec->critical },
		{ "save_mana", 0, 255, &spec->save_mana },
		{ "guild_level", 0, 255, &spec->guild_level },
		{ "regen_hp", 0, 65535, &spec->regen_hp },
		{ "regen_mp", 0, 65535, &spec->regen_mp }
	};

	for (const IntField &field : fields)
	{
		std::int64_t value = *field.target;

		if (!detail::GetInt(table, field.name, field.minimum, field.maximum,
				false, pack, file, record, &value, diagnostic))
			return false;

		*field.target = static_cast<std::int32_t>(value);
	}

	std::int64_t exp = spec->exp;

	if (!detail::GetInt(table, "exp", 0, 9223372036854775807LL, false, pack,
			file, record, &exp, diagnostic))
		return false;

	spec->exp = exp;

	std::int64_t learned = spec->learned_skill;
	std::int64_t magic = spec->magic;

	if (!detail::GetInt(table, "learned_skill", 0, 4294967295LL, false, pack,
			file, record, &learned, diagnostic)
		|| !detail::GetInt(table, "magic", 0, 4294967295LL, false, pack,
			file, record, &magic, diagnostic))
		return false;

	spec->learned_skill = static_cast<std::uint32_t>(learned);
	spec->magic = static_cast<std::uint32_t>(magic);

	const toml::node *scoreNode = table.get("score");

	if (scoreNode == nullptr || scoreNode->as_table() == nullptr)
	{
		return detail::Fail(diagnostic, pack, file, record, "score",
			"missing required table");
	}

	if (!ParseMobScore(*scoreNode->as_table(), &spec->score, pack, file,
			record + ".score", diagnostic))
		return false;

	if (!ParseMobItems(table, "equip", kMaxEquipSlots, &spec->equip, pack,
			file, record, diagnostic)
		|| !ParseMobItems(table, "carry", kMaxCarrySlots, &spec->carry, pack,
			file, record, diagnostic))
		return false;

	std::int32_t skillBar[4] = { 0, 0, 0, 0 };

	if (!detail::GetIntArray(table, "skill_bar", 4, 0, 255, pack, file, record,
			skillBar, diagnostic))
	{
		if (table.get("skill_bar") != nullptr)
			return false;
	}
	else
	{
		for (std::size_t i = 0; i < spec->skill_bar.size(); ++i)
			spec->skill_bar[i] = skillBar[i];
	}

	std::int32_t resist[4] = { 0, 0, 0, 0 };

	if (!detail::GetIntArray(table, "resist", 4, -128, 127, pack, file,
			record, resist, diagnostic))
	{
		if (table.get("resist") != nullptr)
			return false;
	}
	else
	{
		for (std::size_t i = 0; i < spec->resist.size(); ++i)
			spec->resist[i] = resist[i];
	}

	return true;
}

bool ParseMobs(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "mobs";

	if (!detail::CheckKeys(root, { "mob" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "mob", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<MobEntry> parsed;
	std::set<std::pair<std::string, std::string>> keys;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "mob[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "mob",
				"expected a table");
		}

		std::string ns;

		if (!detail::GetString(*table, "namespace", true, &ns, pack, file,
				record, diagnostic))
			return false;

		if (ns != "npc" && ns != "boss")
		{
			return detail::Fail(diagnostic, pack, file, record, "namespace",
				"unknown namespace \"" + ns + "\"", "npc, boss");
		}

		toml::table mob = *table;
		mob.erase("namespace");

		MobEntry entry;
		entry.ns = ns;

		if (!ParseMobSpec(mob, true, &entry.mob, pack, file, record,
				diagnostic))
			return false;

		if (!keys.insert({ entry.ns, entry.mob.name }).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "name",
				"duplicate mob key " + entry.ns + "/" + entry.mob.name);
		}

		if (entry.mob.mob_name.empty())
			entry.mob.mob_name = entry.mob.name;

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const MobEntry &left, const MobEntry &right)
		{
			return std::tie(left.ns, left.mob.name)
				< std::tie(right.ns, right.mob.name);
		});

	snapshot->mobs = std::move(parsed);
	snapshot->has_mobs = true;
	return true;
}

bool ParseSummons(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "summons";

	if (!detail::CheckKeys(root, { "summon" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "summon", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<SummonEntry> parsed;
	std::set<std::int32_t> slots;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "summon[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "summon",
				"expected a table");
		}

		if (!detail::CheckKeys(*table, { "slot", "mob" }, pack, file, record,
				diagnostic))
			return false;

		std::int64_t slot = 0;

		if (!detail::GetInt(*table, "slot", 0, kMaxSummonSlots - 1, true, pack,
				file, record, &slot, diagnostic))
			return false;

		if (!slots.insert(static_cast<std::int32_t>(slot)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "slot",
				"duplicate summon slot " + std::to_string(slot),
				"0-" + std::to_string(kMaxSummonSlots - 1));
		}

		const toml::node *mobNode = table->get("mob");

		if (mobNode == nullptr || mobNode->as_table() == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "mob",
				"missing required table");
		}

		SummonEntry entry;
		entry.slot = static_cast<std::int32_t>(slot);

		if (!ParseMobSpec(*mobNode->as_table(), true, &entry.mob, pack, file,
				record + ".mob", diagnostic))
			return false;

		if (entry.mob.mob_name.empty())
			entry.mob.mob_name = entry.mob.name;

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const SummonEntry &left, const SummonEntry &right)
		{
			return left.slot < right.slot;
		});

	snapshot->summons = std::move(parsed);
	snapshot->has_summons = true;
	return true;
}

bool ParseBaseMobs(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "base_mobs";

	if (!detail::CheckKeys(root, { "base_mob" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "base_mob", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<BaseMobEntry> parsed;
	std::set<std::int32_t> classes;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "base_mob[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "base_mob",
				"expected a table");
		}

		if (!detail::CheckKeys(*table, { "class", "mob" }, pack, file, record,
				diagnostic))
			return false;

		std::int64_t cls = 0;

		if (!detail::GetInt(*table, "class", 0, kMaxBaseMobs - 1, true, pack,
				file, record, &cls, diagnostic))
			return false;

		if (!classes.insert(static_cast<std::int32_t>(cls)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "class",
				"duplicate base class " + std::to_string(cls),
				"0-" + std::to_string(kMaxBaseMobs - 1));
		}

		const toml::node *mobNode = table->get("mob");

		if (mobNode == nullptr || mobNode->as_table() == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "mob",
				"missing required table");
		}

		BaseMobEntry entry;
		entry.cls = static_cast<std::int32_t>(cls);

		if (!ParseMobSpec(*mobNode->as_table(), false, &entry.mob, pack, file,
				record + ".mob", diagnostic))
			return false;

		parsed.push_back(std::move(entry));
	}

	for (std::int32_t cls = 0; cls < kMaxBaseMobs; ++cls)
	{
		if (classes.count(cls) == 0)
		{
			return detail::Fail(diagnostic, pack, file, std::string(),
				"class", "missing base class " + std::to_string(cls),
				"all of 0-" + std::to_string(kMaxBaseMobs - 1));
		}
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const BaseMobEntry &left, const BaseMobEntry &right)
		{
			return left.cls < right.cls;
		});

	snapshot->base_mobs = std::move(parsed);
	snapshot->has_base_mobs = true;
	return true;
}

bool ParseSpawnActions(const toml::table &table, const char *key,
	std::array<std::string, kSpawnActions> *actions,
	const std::string &pack, const std::string &file,
	const std::string &record, Diagnostic *diagnostic)
{
	const toml::array *values = detail::GetArray(table, key, false, pack, file,
		record, diagnostic);

	if (values == nullptr)
	{
		if (table.get(key) != nullptr)
			return false;

		return true;
	}

	if (values->size() != actions->size())
	{
		return detail::Fail(diagnostic, pack, file, record, key,
			"found " + std::to_string(values->size())
				+ " values; expected " + std::to_string(actions->size()),
			std::to_string(actions->size()) + " strings");
	}

	for (std::size_t i = 0; i < values->size(); ++i)
	{
		const std::optional<std::string> encoded =
			(*values)[i].value<std::string>();

		if (!encoded)
		{
			return detail::Fail(diagnostic, pack, file, record,
				std::string(key) + "[" + std::to_string(i) + "]",
				"expected a string");
		}

		std::string decoded;
		std::string error;

		if (!DecodeByteString(*encoded, &decoded, &error))
		{
			return detail::Fail(diagnostic, pack, file, record,
				std::string(key) + "[" + std::to_string(i) + "]", error);
		}

		if (static_cast<std::int32_t>(decoded.size()) >= kSpawnActionLength)
		{
			return detail::Fail(diagnostic, pack, file, record,
				std::string(key) + "[" + std::to_string(i) + "]",
				"action is too long; the legacy field holds at most "
					+ std::to_string(kSpawnActionLength - 1) + " bytes",
				"up to " + std::to_string(kSpawnActionLength - 1)
					+ " bytes");
		}

		(*actions)[i] = decoded;
	}

	return true;
}

bool ParseSpawns(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "spawns";

	if (!detail::CheckKeys(root, { "spawn" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "spawn", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<SpawnEntry> parsed;
	std::set<std::int32_t> indices;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string record = "spawn[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, record, "spawn",
				"expected a table");
		}

		if (!detail::CheckKeys(*table,
				{ "index", "minute_generate", "max_mobs", "min_group",
					"max_group", "route_type", "formation", "leader",
					"follower", "segment", "fight_action", "flee_action",
					"die_action" },
				pack, file, record, diagnostic))
			return false;

		SpawnEntry entry;
		std::int64_t index = 0;

		if (!detail::GetInt(*table, "index", 0, kMaxSpawnIndex, true, pack,
				file, record, &index, diagnostic))
			return false;

		if (!indices.insert(static_cast<std::int32_t>(index)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "index",
				"duplicate spawn index " + std::to_string(index));
		}

		entry.index = static_cast<std::int32_t>(index);

		struct IntField
		{
			const char *name;
			std::int32_t *target;
		};

		const IntField fields[] =
		{
			{ "minute_generate", &entry.minute_generate },
			{ "max_mobs", &entry.max_mobs },
			{ "min_group", &entry.min_group },
			{ "max_group", &entry.max_group },
			{ "route_type", &entry.route_type },
			{ "formation", &entry.formation }
		};

		for (const IntField &field : fields)
		{
			std::int64_t value = *field.target;

			if (!detail::GetInt(*table, field.name, (-2147483647 - 1),
					2147483647, false, pack, file, record, &value, diagnostic))
				return false;

			*field.target = static_cast<std::int32_t>(value);
		}

		if (!detail::GetByteString(*table, "leader", false, &entry.leader,
				pack, file, record, diagnostic)
			|| !detail::GetByteString(*table, "follower", false,
				&entry.follower, pack, file, record, diagnostic))
			return false;

		for (const std::string *name : { &entry.leader, &entry.follower })
		{
			if (name->empty())
				continue;

			if (static_cast<std::int32_t>(name->size()) >= kMobNameLength)
			{
				return detail::Fail(diagnostic, pack, file, record,
					name == &entry.leader ? "leader" : "follower",
					"name is too long; the legacy field holds at most "
						+ std::to_string(kMobNameLength - 1) + " bytes",
					"up to " + std::to_string(kMobNameLength - 1)
						+ " bytes");
			}
		}

		const toml::array *segments = detail::GetArray(*table, "segment", false,
			pack, file, record, diagnostic);

		if (segments == nullptr && table->get("segment") != nullptr)
			return false;

		if (segments != nullptr)
		{
			if (segments->size() > static_cast<std::size_t>(
					kMaxSpawnSegments))
			{
				return detail::Fail(diagnostic, pack, file, record,
					"segment", "found " + std::to_string(segments->size())
						+ " segments; the legacy table holds at most "
						+ std::to_string(kMaxSpawnSegments),
					"up to " + std::to_string(kMaxSpawnSegments)
						+ " segments");
			}

			for (std::size_t s = 0; s < segments->size(); ++s)
			{
				const toml::table *segment = (*segments)[s].as_table();
				const std::string segmentRecord = record + ".segment["
					+ std::to_string(s) + "]";

				if (segment == nullptr)
				{
					return detail::Fail(diagnostic, pack, file,
						segmentRecord, "segment", "expected a table");
				}

				if (!detail::CheckKeys(*segment,
						{ "x", "y", "range", "wait", "action" }, pack, file,
						segmentRecord, diagnostic))
					return false;

				SpawnSegment parsedSegment;

				struct SegmentField
				{
					const char *name;
					std::int64_t minimum;
					std::int64_t maximum;
					std::int32_t *target;
				};

				const SegmentField segmentFields[] =
				{
					{ "x", (-2147483647 - 1), 2147483647, &parsedSegment.x },
					{ "y", (-2147483647 - 1), 2147483647, &parsedSegment.y },
					{ "range", (-2147483647 - 1), 2147483647,
						&parsedSegment.range },
					{ "wait", (-2147483647 - 1), 2147483647,
						&parsedSegment.wait }
				};

				for (const SegmentField &field : segmentFields)
				{
					std::int64_t value = *field.target;

					if (!detail::GetInt(*segment, field.name,
							field.minimum, field.maximum, false, pack, file,
							segmentRecord, &value, diagnostic))
						return false;

					*field.target = static_cast<std::int32_t>(value);
				}

				if (!detail::GetByteString(*segment, "action", false,
						&parsedSegment.action, pack, file, segmentRecord,
						diagnostic))
					return false;

				if (static_cast<std::int32_t>(parsedSegment.action.size())
					>= kSpawnActionLength)
				{
					return detail::Fail(diagnostic, pack, file,
						segmentRecord, "action",
						"action is too long; the legacy field holds at most "
							+ std::to_string(kSpawnActionLength - 1)
							+ " bytes",
						"up to " + std::to_string(kSpawnActionLength - 1)
							+ " bytes");
				}

				entry.segments.push_back(std::move(parsedSegment));
			}
		}

		if (!ParseSpawnActions(*table, "fight_action", &entry.fight_action,
				pack, file, record, diagnostic)
			|| !ParseSpawnActions(*table, "flee_action",
				&entry.flee_action, pack, file, record, diagnostic)
			|| !ParseSpawnActions(*table, "die_action", &entry.die_action,
				pack, file, record, diagnostic))
			return false;

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const SpawnEntry &left, const SpawnEntry &right)
		{
			return left.index < right.index;
		});

	snapshot->spawns = std::move(parsed);
	snapshot->has_spawns = true;
	return true;
}

bool ParseMerchantItems(const toml::table &table, MerchantEntry *entry,
	const std::string &pack, const std::string &file,
	const std::string &record, Diagnostic *diagnostic)
{
	const toml::array *items = detail::GetArray(table, "item", false, pack, file,
		record, diagnostic);

	if (items == nullptr)
	{
		if (table.get("item") != nullptr)
			return false;

		return true;
	}

	std::set<std::int32_t> slots;

	for (std::size_t i = 0; i < items->size(); ++i)
	{
		const toml::table *itemTable = (*items)[i].as_table();
		const std::string itemRecord = record + ".item[" + std::to_string(i)
			+ "]";

		if (itemTable == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, itemRecord, "item",
				"expected a table");
		}

		if (!detail::CheckKeys(*itemTable, { "slot", "item", "stock" }, pack,
				file, itemRecord, diagnostic))
			return false;

		std::int64_t slot = 0;

		if (!detail::GetInt(*itemTable, "slot", 0, kMaxCarrySlots - 1, true,
				pack, file, itemRecord, &slot, diagnostic))
			return false;

		if (!slots.insert(static_cast<std::int32_t>(slot)).second)
		{
			return detail::Fail(diagnostic, pack, file, itemRecord, "slot",
				"duplicate item slot " + std::to_string(slot));
		}

		const toml::array *values = detail::GetArray(*itemTable, "item", true,
			pack, file, itemRecord, diagnostic);

		if (values == nullptr)
			return false;

		if (values->size() != static_cast<std::size_t>(kMobItemEffects * 2 + 1))
		{
			return detail::Fail(diagnostic, pack, file, itemRecord, "item",
				"found " + std::to_string(values->size())
					+ " values; expected " + std::to_string(kMobItemEffects * 2
						+ 1),
				"[index, e0, v0, e1, v1, e2, v2]");
		}

		std::int32_t parsed[7] = {};

		for (std::size_t v = 0; v < values->size(); ++v)
		{
			const std::optional<std::int64_t> value
				= (*values)[v].value<std::int64_t>();

			if (!value)
			{
				return detail::Fail(diagnostic, pack, file, itemRecord,
					"item[" + std::to_string(v) + "]", "expected an integer");
			}

			const std::int64_t maximum = v == 0
				? kMaxItemIndex : 255;

			if (*value < 0 || *value > maximum)
			{
				return detail::Fail(diagnostic, pack, file, itemRecord,
					"item[" + std::to_string(v) + "]",
					"value " + std::to_string(*value)
						+ " is outside the accepted range",
					"0-" + std::to_string(maximum));
			}

			parsed[v] = static_cast<std::int32_t>(*value);
		}

		std::int64_t stock = 0;

		if (!detail::GetInt(*itemTable, "stock", 0, kMaxMerchantStock, true,
				pack, file, itemRecord, &stock, diagnostic))
			return false;

		MerchantItem item;
		item.slot = static_cast<std::int32_t>(slot);
		item.item.index = parsed[0];

		for (std::int32_t e = 0; e < kMobItemEffects; ++e)
		{
			item.item.effects[e].effect = parsed[1 + e * 2];
			item.item.effects[e].value = parsed[2 + e * 2];
		}

		item.stock = static_cast<std::int32_t>(stock);
		entry->items.push_back(std::move(item));
	}

	std::sort(entry->items.begin(), entry->items.end(),
		[](const MerchantItem &left, const MerchantItem &right)
		{
			return left.slot < right.slot;
		});

	return true;
}

bool ParseMerchants(const toml::table &root, Snapshot *snapshot,
	const std::string &file, Diagnostic *diagnostic)
{
	const std::string pack = "merchants";

	if (!detail::CheckKeys(root, { "merchant" }, pack, file, std::string(),
			diagnostic))
		return false;

	const toml::array *records = detail::GetArray(root, "merchant", true, pack,
		file, std::string(), diagnostic);

	if (records == nullptr)
		return false;

	std::vector<MerchantEntry> parsed;
	std::set<std::int32_t> slots;
	std::set<std::int32_t> generators;

	for (std::size_t i = 0; i < records->size(); ++i)
	{
		const toml::table *table = (*records)[i].as_table();
		const std::string indexed = "merchant[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			return detail::Fail(diagnostic, pack, file, indexed, "merchant",
				"expected a table");
		}

		std::int64_t slot = 0;

		if (!detail::GetInt(*table, "slot", 0, kMaxMerchants - 1, true, pack,
				file, indexed, &slot, diagnostic))
			return false;

		const std::string record = "merchant[" + std::to_string(slot) + "]";

		if (!detail::CheckKeys(*table,
				{ "slot", "mob_name", "generate_index", "renew_seconds",
					"reborn_seconds", "item" },
				pack, file, record, diagnostic))
			return false;

		if (!slots.insert(static_cast<std::int32_t>(slot)).second)
		{
			return detail::Fail(diagnostic, pack, file, record, "slot",
				"duplicate merchant slot " + std::to_string(slot));
		}

		MerchantEntry entry;
		entry.slot = static_cast<std::int32_t>(slot);

		if (!detail::GetByteString(*table, "mob_name", true, &entry.mob_name,
				pack, file, record, diagnostic))
			return false;

		if (entry.mob_name.empty())
		{
			return detail::Fail(diagnostic, pack, file, record, "mob_name",
				"must not be empty");
		}

		if (static_cast<std::int32_t>(entry.mob_name.size()) >= kMobNameLength)
		{
			return detail::Fail(diagnostic, pack, file, record, "mob_name",
				"name is too long; the legacy field holds at most "
					+ std::to_string(kMobNameLength - 1) + " bytes",
				"up to " + std::to_string(kMobNameLength - 1) + " bytes");
		}

		std::int64_t generator = 0;

		if (!detail::GetInt(*table, "generate_index", 0, kMaxSpawnIndex, true,
				pack, file, record, &generator, diagnostic))
			return false;

		if (!generators.insert(static_cast<std::int32_t>(generator)).second)
		{
			return detail::Fail(diagnostic, pack, file, record,
				"generate_index", "duplicate generator "
					+ std::to_string(generator));
		}

		entry.generate_index = static_cast<std::int32_t>(generator);

		std::int64_t renew = 0;
		std::int64_t reborn = 0;

		if (!detail::GetInt(*table, "renew_seconds", 0, 2147483647, false,
				pack, file, record, &renew, diagnostic)
			|| !detail::GetInt(*table, "reborn_seconds", 0, 2147483647, false,
				pack, file, record, &reborn, diagnostic))
			return false;

		entry.renew_seconds = static_cast<std::int32_t>(renew);
		entry.reborn_seconds = static_cast<std::int32_t>(reborn);

		if (!ParseMerchantItems(*table, &entry, pack, file, record,
				diagnostic))
			return false;

		parsed.push_back(std::move(entry));
	}

	std::sort(parsed.begin(), parsed.end(),
		[](const MerchantEntry &left, const MerchantEntry &right)
		{
			return left.slot < right.slot;
		});

	snapshot->merchants = std::move(parsed);
	snapshot->has_merchants = true;
	return true;
}

} // namespace

bool ValidateReferences(const Snapshot &snapshot, Diagnostic *diagnostic)
{
	std::set<std::int32_t> itemIndices;

	for (const ItemEntry &item : snapshot.items)
		itemIndices.insert(item.index);

	std::set<std::int32_t> effectIds;

	for (const EffectEntry &effect : snapshot.effects)
		effectIds.insert(effect.id);

	if (snapshot.has_items)
	{
		for (const ItemEntry &item : snapshot.items)
		{
			for (std::size_t e = 0; e < item.effects.size(); ++e)
			{
				const ItemEffect &effect = item.effects[e];

				if (effect.effect == 0 && effect.value == 0)
					continue;

				if (effectIds.count(effect.effect) == 0)
				{
					return detail::Fail(diagnostic, "items",
						std::string(), "item[" + std::to_string(item.index) + "]",
						"effects[" + std::to_string(e) + "]",
						"effect " + std::to_string(effect.effect)
							+ " is absent from the effects pack");
				}
			}
		}
	}

	auto missing = [&](const char *pack, const std::string &record,
		std::int32_t index) -> bool
	{
		if (itemIndices.count(index) != 0)
			return false;

		detail::Fail(diagnostic, pack, std::string(), record, "index",
			"item index " + std::to_string(index)
				+ " is absent from the item pack");
		return true;
	};

	for (const InitItemEntry &item : snapshot.init_items)
	{
		if (missing("init_items",
				"item[" + std::to_string(item.ordinal) + "]", item.index))
			return false;
	}

	for (const LevelItemEntry &entry : snapshot.level_items)
	{
		const std::string record = "class " + std::to_string(entry.cls)
			+ " build " + std::to_string(entry.build) + " level "
			+ std::to_string(entry.level);

		if (missing("level_items", record, entry.item.index))
			return false;
	}

	for (const CastleQuestEntry &quest : snapshot.castle_quests)
	{
		for (const CastlePrize &prize : quest.prizes)
		{
			if (prize.item.index == 0)
				continue;

			if (missing("castle_quests",
					"quest " + std::to_string(quest.id) + " prize "
						+ std::to_string(prize.slot),
					prize.item.index))
				return false;
		}
	}

	if (snapshot.has_spawns)
	{
		std::set<std::string> npcNames;

		for (const MobEntry &mob : snapshot.mobs)
		{
			if (mob.ns == "npc")
				npcNames.insert(mob.mob.name);
		}

		for (const SpawnEntry &spawn : snapshot.spawns)
		{
			const std::pair<const char *, const std::string *> references[] =
			{
				{ "leader", &spawn.leader },
				{ "follower", &spawn.follower }
			};

			for (const auto &reference : references)
			{
				if (reference.second->empty())
					continue;

				if (npcNames.count(*reference.second) != 0)
					continue;

				return detail::Fail(diagnostic, "spawns", std::string(),
					"spawn[" + std::to_string(spawn.index) + "]",
					reference.first,
					"mob \"" + *reference.second
						+ "\" is absent from the mobs pack");
			}
		}
	}

	if (snapshot.has_merchants && snapshot.has_spawns)
	{
		for (const MerchantEntry &merchant : snapshot.merchants)
		{
			if (FindSpawn(snapshot, merchant.generate_index) != nullptr)
				continue;

			return detail::Fail(diagnostic, "merchants", std::string(),
				"merchant[" + std::to_string(merchant.slot) + "]",
				"generate_index",
				"spawn generator "
					+ std::to_string(merchant.generate_index)
					+ " is absent from the spawns pack");
		}
	}

	return true;
}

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

	case PackId::Items:
		return ParseItems(root, snapshot, file, diagnostic);

	case PackId::Skills:
		return ParseSkills(root, snapshot, file, diagnostic);

	case PackId::Messages:
		return ParseMessages(root, snapshot, file, diagnostic);

	case PackId::MobNames:
		return ParseMobNames(root, snapshot, file, diagnostic);

	case PackId::Mobs:
		return ParseMobs(root, snapshot, file, diagnostic);

	case PackId::Summons:
		return ParseSummons(root, snapshot, file, diagnostic);

	case PackId::BaseMobs:
		return ParseBaseMobs(root, snapshot, file, diagnostic);

	case PackId::Spawns:
		return ParseSpawns(root, snapshot, file, diagnostic);

	case PackId::Merchants:
		return ParseMerchants(root, snapshot, file, diagnostic);

	case PackId::Maps:
		return ParseMaps(root, snapshot, file, diagnostic);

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

	case PackId::Items:
		return static_cast<std::int32_t>(snapshot.items.size());

	case PackId::Skills:
		return static_cast<std::int32_t>(snapshot.skills.size());

	case PackId::Messages:
		return static_cast<std::int32_t>(snapshot.messages.size());

	case PackId::MobNames:
		return static_cast<std::int32_t>(snapshot.mob_names.size());

	case PackId::Mobs:
		return static_cast<std::int32_t>(snapshot.mobs.size());

	case PackId::Summons:
		return static_cast<std::int32_t>(snapshot.summons.size());

	case PackId::BaseMobs:
		return static_cast<std::int32_t>(snapshot.base_mobs.size());

	case PackId::Spawns:
		return static_cast<std::int32_t>(snapshot.spawns.size());

	case PackId::Merchants:
		return static_cast<std::int32_t>(snapshot.merchants.size());

	case PackId::Maps:
		// One heightmap and one attribute-map sidecar.
		return 2;

	case PackId::Unknown:
		break;
	}

	return 0;
}

const MobEntry *FindMob(const Snapshot &snapshot, const std::string &ns,
	const std::string &name)
{
	for (const MobEntry &entry : snapshot.mobs)
	{
		if (entry.ns == ns && entry.mob.name == name)
			return &entry;
	}

	return nullptr;
}

const SummonEntry *FindSummon(const Snapshot &snapshot, std::int32_t slot)
{
	for (const SummonEntry &entry : snapshot.summons)
	{
		if (entry.slot == slot)
			return &entry;
	}

	return nullptr;
}

const BaseMobEntry *FindBaseMob(const Snapshot &snapshot, std::int32_t cls)
{
	for (const BaseMobEntry &entry : snapshot.base_mobs)
	{
		if (entry.cls == cls)
			return &entry;
	}

	return nullptr;
}

const SpawnEntry *FindSpawn(const Snapshot &snapshot, std::int32_t index)
{
	for (const SpawnEntry &entry : snapshot.spawns)
	{
		if (entry.index == index)
			return &entry;
	}

	return nullptr;
}

} // namespace content
