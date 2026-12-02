/*
 * Converter, verifier, linter and migration determinism tests.
 */

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "content/Convert.h"
#include "content/Loader.h"

namespace
{

struct TempDir
{
	TempDir()
	{
		static int counter = 0;
		path = std::filesystem::temp_directory_path()
			/ ("w2pp_fidelity_" + std::to_string(++counter) + "_"
				+ std::to_string(std::hash<std::string>()(
					std::to_string(std::filesystem::file_time_type::clock::now()
						.time_since_epoch().count()))));
		std::filesystem::create_directories(path);
	}

	~TempDir()
	{
		std::error_code code;
		std::filesystem::remove_all(path, code);
	}

	std::filesystem::path path;
};

std::string Fixture()
{
	return std::string(W2PP_SOURCE_DIR) + "/tests/fixtures/content/legacy";
}

std::string ReadFile(const std::filesystem::path &path)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
		return std::string();

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	return buffer.str();
}

void WriteFile(const std::filesystem::path &path, const std::string &text)
{
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

} // namespace

TEST_CASE("the golden legacy tree converts with the documented quirks",
	"[content][convert]")
{
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));
	REQUIRE(result.rejected == 0);
	REQUIRE(result.mapped > 0);
	REQUIRE(result.defaulted > 0);

	const content::Snapshot &snapshot = result.snapshot;

	REQUIRE(snapshot.effects.size() == 4);
	REQUIRE(snapshot.guilds.size() == 3);
	REQUIRE(snapshot.init_items.size() == 2);
	REQUIRE(snapshot.level_items.size() == 2);
	REQUIRE(snapshot.castle_quests.size() == 2);
	REQUIRE(snapshot.items.size() == 8);
	REQUIRE(snapshot.skills.size() == 2);
	REQUIRE(snapshot.messages.size() == 2);
	REQUIRE(snapshot.mob_names.size() == 2);

	REQUIRE(snapshot.items[1].index == 101);
	REQUIRE(snapshot.items[1].name == "DaggerPlus");
	REQUIRE(snapshot.items[1].effects[0].effect == 2);
	REQUIRE(snapshot.items[1].effects[0].value == 4);
	REQUIRE(snapshot.items[2].index == 290);
	REQUIRE(snapshot.items[2].pos == -32768);
	REQUIRE(snapshot.items[2].effects[0].value == 307);
	REQUIRE(snapshot.items[7].index == 5026);
	REQUIRE(snapshot.items[7].name == "Flash");
	REQUIRE(snapshot.items[7].mesh == -1);
	REQUIRE(snapshot.items[7].texture == 26);
	REQUIRE(snapshot.skills[0].index == 1);
	REQUIRE(snapshot.skills[0].affect_time == 2);
	REQUIRE(snapshot.skills[1].action[5] == 4);
	REQUIRE(snapshot.messages[0].text == "Hello");
	REQUIRE(snapshot.mob_names[1].display == "Goblin");

	// The CP949-mangled mage keyword is the last writer for the PO table.
	REQUIRE(snapshot.rates.po[0] == 70);
	REQUIRE(snapshot.rates.po[3] == 55);
	REQUIRE(snapshot.rates.pl[0] == 80);
	REQUIRE(snapshot.rates.po_grade[0] == 2);
	REQUIRE(snapshot.rates.pl_grade[4] == 4);
	REQUIRE(snapshot.rates.coin[0] == 12345);
	REQUIRE(snapshot.rates.exp[0][0] == 1500);
	REQUIRE(snapshot.rates.tiny_base == 20);

	const content::GuildEntry &solo = snapshot.guilds[2];
	REQUIRE(solo.group == 0);
	REQUIRE(solo.server == 1);
	REQUIRE(solo.guild == 1);
	REQUIRE(solo.names[0] == "Solo");
	REQUIRE(solo.names[1].empty());
	REQUIRE(solo.names[2].empty());
	REQUIRE(solo.names[3].empty());

	REQUIRE(snapshot.init_items[0].ordinal == 0);
	REQUIRE(snapshot.init_items[0].index == 100);
	REQUIRE(snapshot.init_items[1].index == 101);

	const content::LevelItemMatrix matrix
		= content::ExpandLevelItems(snapshot.level_items);
	REQUIRE(matrix[0][0][10].index == 500);
	REQUIRE(matrix[3][3][10].index == 500);
	REQUIRE(matrix[0][1][5].index == 900);
	REQUIRE(matrix[3][1][5].index == 0);

	const content::CastleQuestEntry &first = snapshot.castle_quests[0];
	REQUIRE(first.party_prize);
	REQUIRE(first.exp_prize[2] == 2000);
	REQUIRE(first.exp_prize[3] == 3000);
	REQUIRE(first.exp_prize[4] == 3000);
	REQUIRE(first.prizes.size() == 1);
	REQUIRE(first.prizes[0].slot == 0);
	REQUIRE(first.prizes[0].item.index == 400);
}

TEST_CASE("a migrated pack set verifies and lints against the legacy tree",
	"[content][migrate][verify]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;

	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));
	REQUIRE(std::filesystem::exists(out.path / "manifest.toml"));
	REQUIRE(std::filesystem::exists(out.path / "effects.toml"));
	REQUIRE(std::filesystem::exists(out.path / "rates.toml"));

	REQUIRE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(content::LintPackSet(out.path.string(), &error));

	content::Snapshot loaded;
	content::Diagnostic diagnostic;
	REQUIRE(content::LoadSnapshotForAll(out.path.string(),
		(out.path / "manifest.toml").string(), true, &loaded, &diagnostic));
	REQUIRE(loaded.has_effects);
	REQUIRE(loaded.has_rates);
	REQUIRE(loaded.has_guilds);
	REQUIRE(loaded.has_init_items);
	REQUIRE(loaded.has_level_items);
	REQUIRE(loaded.has_castle_quests);
}

TEST_CASE("two migrations of the same tree are byte-identical",
	"[content][migrate][deterministic]")
{
	TempDir first;
	TempDir second;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;

	REQUIRE(content::WritePackSet(result.snapshot, first.path.string(), false,
		&error));
	REQUIRE(content::WritePackSet(result.snapshot, second.path.string(), false,
		&error));

	for (const char *name : { "manifest.toml", "effects.toml", "rates.toml",
			"guilds.toml", "init_items.toml", "level_items.toml",
			"castle_quests.toml", "items.toml", "skills.toml",
			"messages.toml", "mob_names.toml", "mobs.toml", "summons.toml",
			"base_mobs.toml", "spawns.toml", "merchants.toml" })
	{
		INFO(name);
		REQUIRE(ReadFile(first.path / name) == ReadFile(second.path / name));
	}
}

TEST_CASE("migration refuses to overwrite operator output",
	"[content][migrate]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;

	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));
	REQUIRE_FALSE(content::WritePackSet(result.snapshot, out.path.string(),
		false, &error));
	REQUIRE(error.find("refusing to overwrite") != std::string::npos);
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), true,
		&error));
}

TEST_CASE("the item converter reports overrides and keeps base-only rows",
	"[content][convert][items]")
{
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	bool overrideReported = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.file == "extraitem.csv"
			&& report.status == "defaulted"
			&& report.message.find("overrides") != std::string::npos)
			overrideReported = true;
	}

	REQUIRE(overrideReported);

	bool baseOnly = false;

	for (const content::ItemEntry &item : result.snapshot.items)
	{
		if (item.index == 100 && item.name == "Sword")
			baseOnly = true;
	}

	REQUIRE(baseOnly);
}

TEST_CASE("the item converter rejects an unknown effect name",
	"[content][convert][items]")
{
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "SkillData.csv", "Language.txt", "MobName.txt",
			"Settings" })
	{
		std::filesystem::copy(Fixture() + "/" + name,
			source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	WriteFile(source.path / "itemlist.csv",
		"100 Sword 1.2 0.0.0.0.0 0 10 0 0 1 EF_MISSING 1\n");

	content::ConvertResult result;
	REQUIRE_FALSE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.rejected > 0);

	bool named = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.status == "rejected"
			&& report.message.find("EF_MISSING") != std::string::npos)
			named = true;
	}

	REQUIRE(named);
}

TEST_CASE("legacy effect aliases resolve to the working client ids",
	"[content][convert][items]")
{
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "SkillData.csv", "Language.txt", "MobName.txt",
			"Settings" })
	{
		std::filesystem::copy(Fixture() + "/" + name,
			source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	std::string effects = ReadFile(source.path / "ItemEffect.h");
	effects += "#define EF_CLASS 18\n"
		"#define EF_GRID 33\n"
		"#define EF_WDAY 106\n"
		"#define EF_HOUR 107\n"
		"#define EF_MIN 108\n"
		"#define EF_MOBTYPE 112\n";
	WriteFile(source.path / "ItemEffect.h", effects);

	WriteFile(source.path / "itemlist.csv",
		"3911,Fada_Verde(7dias),2773.0,0.0.0.0.0,0,50000,8192,0,19,"
		"EF_CLASS,255,EF_GRID,0,EF_MONTH,7,EF_HOUR,0,EF_MINUTE,0\n");

	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.rejected == 0);
	REQUIRE(result.snapshot.items.size() == 1);

	const content::ItemEntry &item = result.snapshot.items[0];
	REQUIRE(item.index == 3911);

	// The working client table stores EF_WDAY (106) and EF_MIN (108) here.
	REQUIRE(item.effects[0].effect == 18);
	REQUIRE(item.effects[1].effect == 33);
	REQUIRE(item.effects[2].effect == 106);
	REQUIRE(item.effects[2].value == 7);
	REQUIRE(item.effects[3].effect == 107);
	REQUIRE(item.effects[4].effect == 108);
}

TEST_CASE("verify reports a corrupted item effect and price",
	"[content][verify][items]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string items = ReadFile(out.path / "items.toml");
	REQUIRE(items.find("effects = [[2, 4]]") != std::string::npos);
	const std::size_t effect = items.find("[[2, 4]]");
	REQUIRE(effect != std::string::npos);
	items.replace(effect, 8, "[[2, 5]]");
	WriteFile(out.path / "items.toml", items);

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(error.find("items") != std::string::npos);

	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), true,
		&error));
	items = ReadFile(out.path / "items.toml");
	REQUIRE(items.find("price = 60") != std::string::npos);
	items.replace(items.find("price = 60"), 10, "price = 61");
	WriteFile(out.path / "items.toml", items);

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(error.find("items") != std::string::npos);
}

TEST_CASE("verify reports a corrupted message text", "[content][verify][text]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string messages = ReadFile(out.path / "messages.toml");
	REQUIRE(messages.find("Hello") != std::string::npos);
	messages.replace(messages.find("Hello"), 5, "Jello");
	WriteFile(out.path / "messages.toml", messages);

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(error.find("messages") != std::string::npos);
}

TEST_CASE("verify reports a corrupted effect name", "[content][verify]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string effects = ReadFile(out.path / "effects.toml");
	REQUIRE(effects.find("EF_LEVEL") != std::string::npos);
	const std::size_t at = effects.find("EF_LEVEL");
	effects.replace(at, 8, "EF_LEVELX");
	WriteFile(out.path / "effects.toml", effects);

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(error.find("effects") != std::string::npos);
}

TEST_CASE("verify reports a corrupted castle prize", "[content][verify]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string quests = ReadFile(out.path / "castle_quests.toml");
	const std::string needle = "index = 400";
	REQUIRE(quests.find(needle) != std::string::npos);
	quests.replace(quests.find(needle), needle.size(), "index = 999");
	WriteFile(out.path / "castle_quests.toml", quests);

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(error.find("castle_quests") != std::string::npos);
}

TEST_CASE("conversion rejects a legacy record outside its accepted range",
	"[content][migrate]")
{
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "Settings" })
	{
		std::filesystem::copy(Fixture() + "/" + name,
			source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	WriteFile(source.path / "Settings/SancRate.txt",
		"PO 0 999\nPL 0 80\nPO_A 1\nPL_A 1\n");

	content::ConvertResult result;
	REQUIRE_FALSE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.rejected > 0);
	REQUIRE(result.error.find("rejected") != std::string::npos);
}
