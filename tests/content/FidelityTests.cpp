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
			"castle_quests.toml" })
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
