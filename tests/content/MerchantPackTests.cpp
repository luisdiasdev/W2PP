/*
 * Merchant pack tests: parsing, serialization, conversion, verification, lint
 * warnings and the legacy STRUCT_MERC apply.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Basedef.h"

#include "content/Convert.h"
#include "content/LegacyApply.h"
#include "content/Loader.h"
#include "content/Packs.h"
#include "content/Serialize.h"
#include "content/Sha256.h"

namespace
{

content::Snapshot Parse(content::PackId id, const std::string &text,
	std::string *error = nullptr)
{
	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	if (!content::ParsePackText(id, text, "pack.toml", &snapshot, &diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return content::Snapshot();
	}

	return snapshot;
}

struct TempDir
{
	TempDir()
	{
		static int counter = 0;
		path = std::filesystem::temp_directory_path()
			/ ("w2pp_merchant_" + std::to_string(++counter) + "_"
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
	std::filesystem::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void CopyFixture(const std::filesystem::path &root)
{
	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "itemlist.csv", "extraitem.csv", "SkillData.csv",
			"Language.txt", "MobName.txt", "NPCGener.txt", "Settings", "npc",
			"Boss", "BaseSummon", "BaseMob" })
	{
		std::filesystem::copy(Fixture() + "/" + name, root / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}
}

// Rewrites the manifest hash after a test edits a pack, so verification reaches
// the field comparison instead of stopping at the hash check.
void RefreshHash(const std::filesystem::path &root, const std::string &packFile)
{
	const std::string text = ReadFile(root / packFile);
	const std::string hash = content::Sha256Hex(text);
	std::string manifest = ReadFile(root / "manifest.toml");
	const std::string needle = "file = \"" + packFile + "\"";
	const std::size_t entry = manifest.find(needle);

	if (entry == std::string::npos)
		return;

	const std::size_t sha = manifest.find("sha256 = \"", entry);

	if (sha == std::string::npos)
		return;

	manifest.replace(sha + 10, 64, hash);
	WriteFile(root / "manifest.toml", manifest);
}

std::string RemovePackEntry(const std::string &manifest,
	const std::string &packId)
{
	std::string result;
	std::size_t start = 0;

	while (start < manifest.size())
	{
		const std::size_t next = manifest.find("\n[[pack]]", start);
		const std::size_t end = next == std::string::npos
			? manifest.size() : next + 1;
		const std::string block = manifest.substr(start, end - start);

		if (block.find("id = \"" + packId + "\"") == std::string::npos)
			result += block;

		start = end;
	}

	return result;
}

const char *const kValid =
	"[[merchant]]\n"
	"slot = 0\n"
	"mob_name = \"Merc_Zakum\"\n"
	"generate_index = 6500\n"
	"renew_seconds = 86400\n"
	"reborn_seconds = 86400\n"
	"\n[[merchant.item]]\n"
	"slot = 0\n"
	"item = [5338, 1, 2, 3, 4, 5, 6]\n"
	"stock = 5\n";

} // namespace

TEST_CASE("the merchant pack validates slots, generators and sparse items",
	"[content][merchants]")
{
	content::Snapshot snapshot = Parse(content::PackId::Merchants, kValid);
	REQUIRE(snapshot.has_merchants);
	REQUIRE(snapshot.merchants.size() == 1);

	const content::MerchantEntry &merchant = snapshot.merchants[0];
	REQUIRE(merchant.slot == 0);
	REQUIRE(merchant.mob_name == "Merc_Zakum");
	REQUIRE(merchant.generate_index == 6500);
	REQUIRE(merchant.renew_seconds == 86400);
	REQUIRE(merchant.reborn_seconds == 86400);
	REQUIRE(merchant.items.size() == 1);
	REQUIRE(merchant.items[0].slot == 0);
	REQUIRE(merchant.items[0].item.index == 5338);
	REQUIRE(merchant.items[0].item.effects[0].effect == 1);
	REQUIRE(merchant.items[0].item.effects[2].value == 6);
	REQUIRE(merchant.items[0].stock == 5);

	std::string error;

	REQUIRE(Parse(content::PackId::Merchants,
		std::string(kValid) + "\n[[merchant]]\nslot = 0\n"
			"mob_name = \"Other\"\ngenerate_index = 6501\n",
		&error).merchants.empty());
	REQUIRE(error.find("duplicate merchant slot") != std::string::npos);

	REQUIRE(Parse(content::PackId::Merchants,
		std::string(kValid) + "\n[[merchant]]\nslot = 1\n"
			"mob_name = \"Other\"\ngenerate_index = 6500\n",
		&error).merchants.empty());
	REQUIRE(error.find("duplicate generator") != std::string::npos);

	REQUIRE(Parse(content::PackId::Merchants,
		"[[merchant]]\nslot = 0\nmob_name = \"Merc\"\n", &error).merchants.empty());
	REQUIRE(error.find("missing required field") != std::string::npos);

	REQUIRE(Parse(content::PackId::Merchants,
		"[[merchant]]\nslot = 0\nmob_name = \"Merc\"\ngenerate_index = 0\n"
		"[[merchant.item]]\nslot = 64\nitem = [1, 0, 0, 0, 0, 0, 0]\n"
		"stock = 1\n", &error).merchants.empty());
	REQUIRE(error.find("0-63") != std::string::npos);

	REQUIRE(Parse(content::PackId::Merchants,
		"[[merchant]]\nslot = 0\nmob_name = \"Merc\"\ngenerate_index = 0\n"
		"[[merchant.item]]\nslot = 0\nitem = [1, 0, 0, 0, 0, 0, 0]\n"
		"stock = -1\n", &error).merchants.empty());
	REQUIRE(error.find("0-32767") != std::string::npos);

	REQUIRE(Parse(content::PackId::Merchants,
		"[[merchant]]\nslot = 0\nmob_name = \"Merc\"\ngenerate_index = 0\n"
		"[[merchant.item]]\nslot = 0\nitem = [1, 0, 0]\nstock = 1\n",
		&error).merchants.empty());
	REQUIRE(error.find("expected 7") != std::string::npos);
}

TEST_CASE("merchants serialize deterministically and round-trip",
	"[content][merchants][serialize]")
{
	content::Snapshot snapshot = Parse(content::PackId::Merchants, kValid);
	REQUIRE(snapshot.merchants.size() == 1);

	const content::SerializedPack first
		= content::SerializePack(content::PackId::Merchants, snapshot);
	const content::SerializedPack second
		= content::SerializePack(content::PackId::Merchants, snapshot);

	REQUIRE(first.records == 1);
	REQUIRE(first.text == second.text);
	REQUIRE(first.text.find("[[merchant.item]]") != std::string::npos);

	content::Snapshot reparsed = Parse(content::PackId::Merchants, first.text);
	REQUIRE(reparsed.merchants.size() == 1);
	REQUIRE(reparsed.merchants[0].generate_index == 6500);
	REQUIRE(reparsed.merchants[0].items[0].item.index == 5338);
	REQUIRE(reparsed.merchants[0].items[0].stock == 5);
}

TEST_CASE("the merchant pack is TMSrv-only and required at startup",
	"[content][merchants][loader]")
{
	REQUIRE(content::RequiredFor(content::PackId::Merchants,
		content::Process::GameServer));
	REQUIRE_FALSE(content::RequiredFor(content::PackId::Merchants,
		content::Process::DbServer));

	TempDir out;
	content::ConvertResult converted;

	REQUIRE(content::ConvertLegacy(Fixture(), &converted));

	// TMSrv now requires the maps pack; the merchant fixture only covers the
	// merchant tables.
	converted.snapshot.has_maps = true;
	converted.snapshot.maps.heightmap.file = "maps/world.heightmap";
	converted.snapshot.maps.heightmap.bytes.assign(
		content::kHeightmapBytes, 0);
	converted.snapshot.maps.attribute_map.file = "maps/world.attribute";
	converted.snapshot.maps.attribute_map.bytes.assign(
		content::kAttributeMapBytes, 0);

	REQUIRE(content::WritePackSet(converted.snapshot, out.path.string(),
		false, nullptr));

	content::Snapshot loaded;
	content::Diagnostic diagnostic;
	REQUIRE(content::LoadSnapshot(out.path.string(),
		(out.path / "manifest.toml").string(), content::Process::GameServer,
		true, &loaded, &diagnostic));
	REQUIRE(loaded.has_merchants);
	REQUIRE(loaded.merchants.size() == 1);

	const std::string manifest = ReadFile(out.path / "manifest.toml");
	WriteFile(out.path / "manifest.toml",
		RemovePackEntry(manifest, "merchants"));

	content::Snapshot missing;
	REQUIRE_FALSE(content::LoadSnapshot(out.path.string(),
		(out.path / "manifest.toml").string(), content::Process::GameServer,
		true, &missing, &diagnostic));
	REQUIRE(diagnostic.pack == "merchants");
	REQUIRE(diagnostic.message.find("absent") != std::string::npos);
}

TEST_CASE("a merchant pointing at a missing generator fails validation",
	"[content][merchants][references]")
{
	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE(content::ParsePackText(content::PackId::Spawns,
		"[[spawn]]\nindex = 3\n", "spawns.toml", &snapshot,
		&diagnostic));
	REQUIRE(content::ParsePackText(content::PackId::Merchants,
		"[[merchant]]\nslot = 6\nmob_name = \"Merc\"\ngenerate_index = 99\n",
		"merchants.toml", &snapshot, &diagnostic));

	REQUIRE_FALSE(content::ValidateReferences(snapshot, &diagnostic));
	REQUIRE(diagnostic.Text().find("merchant[6]") != std::string::npos);
	REQUIRE(diagnostic.Text().find("99") != std::string::npos);
}

TEST_CASE("the converter reads the whole MobMerc item line",
	"[content][merchants][convert]")
{
	TempDir source;
	CopyFixture(source.path);

	WriteFile(source.path / "Settings" / "MobMerc.txt",
		"// example tree\n"
		"#\t[   0]\n"
		"MobName:\tMerc_Zakum\n"
		"GenerateIndex:\t6500\n"
		"RenewTime:\t86400\n"
		"RebornTime:\t86400\n"
		"Item_0:\t5338 0 0 0 0 0 0 - 5\n");

	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.rejected == 0);
	REQUIRE(result.snapshot.merchants.size() == 1);

	const content::MerchantEntry &merchant = result.snapshot.merchants[0];
	REQUIRE(merchant.slot == 0);
	REQUIRE(merchant.mob_name == "Merc_Zakum");
	REQUIRE(merchant.generate_index == 6500);
	REQUIRE(merchant.renew_seconds == 86400);
	REQUIRE(merchant.reborn_seconds == 86400);
	REQUIRE(merchant.items.size() == 1);
	REQUIRE(merchant.items[0].slot == 0);
	REQUIRE(merchant.items[0].item.index == 5338);
	REQUIRE(merchant.items[0].stock == 5);
}

TEST_CASE("the converter keeps section order and parses effect pairs",
	"[content][merchants][convert]")
{
	TempDir source;
	CopyFixture(source.path);

	WriteFile(source.path / "Settings" / "MobMerc.txt",
		"#\t[   1]\n"
		"MobName:\tLobo\n"
		"GenerateIndex:\t0\n"
		"Item_0:\t100 1 2 3 4 5 6 - 7\n"
		"#\t[   0]\n"
		"MobName:\tKefra\n"
		"GenerateIndex:\t2\n");

	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.snapshot.merchants.size() == 2);
	REQUIRE(result.snapshot.merchants[0].slot == 0);
	REQUIRE(result.snapshot.merchants[0].mob_name == "Lobo");
	REQUIRE(result.snapshot.merchants[1].slot == 1);
	REQUIRE(result.snapshot.merchants[1].mob_name == "Kefra");

	const content::MerchantItem &item = result.snapshot.merchants[0].items[0];
	REQUIRE(item.item.effects[0].effect == 1);
	REQUIRE(item.item.effects[0].value == 2);
	REQUIRE(item.item.effects[1].effect == 3);
	REQUIRE(item.item.effects[1].value == 4);
	REQUIRE(item.item.effects[2].effect == 5);
	REQUIRE(item.item.effects[2].value == 6);
	REQUIRE(item.stock == 7);
}

TEST_CASE("the converter rejects malformed merchant records",
	"[content][merchants][convert]")
{
	struct Case
	{
		const char *name;
		const char *text;
		const char *needle;
	};

	const Case cases[] =
	{
		{ "before first section",
			"MobName:\tGhost\n#\t[0]\nMobName:\tLobo\nGenerateIndex:\t0\n",
			"before the first section" },
		{ "duplicate item slot",
			"#\t[0]\nMobName:\tLobo\nGenerateIndex:\t0\n"
			"Item_0:\t100 0 0 0 0 0 0 - 1\n"
			"Item_0:\t101 0 0 0 0 0 0 - 1\n",
			"duplicate item slot" },
		{ "negative stock",
			"#\t[0]\nMobName:\tLobo\nGenerateIndex:\t0\n"
			"Item_0:\t100 0 0 0 0 0 0 - -1\n",
			"stock must be" },
		{ "missing mob name",
			"#\t[0]\nGenerateIndex:\t0\n",
			"no MobName" },
		{ "missing generator",
			"#\t[0]\nMobName:\tLobo\n",
			"no GenerateIndex" },
		{ "bad item slot",
			"#\t[0]\nMobName:\tLobo\nGenerateIndex:\t0\n"
			"Item_64:\t100 0 0 0 0 0 0 - 1\n",
			"item slot must be" }
	};

	for (const Case &test : cases)
	{
		TempDir source;
		CopyFixture(source.path);
		WriteFile(source.path / "Settings" / "MobMerc.txt", test.text);

		content::ConvertResult result;
		INFO(test.name);
		REQUIRE_FALSE(content::ConvertLegacy(source.path.string(), &result));
		REQUIRE(result.rejected > 0);

		bool found = false;

		for (const content::RecordReport &report : result.reports)
		{
			if (report.status == "rejected"
				&& report.message.find(test.needle) != std::string::npos)
				found = true;
		}

		REQUIRE(found);
	}
}

TEST_CASE("the converter reports empty merchant sections as defaulted",
	"[content][merchants][convert]")
{
	TempDir source;
	CopyFixture(source.path);

	WriteFile(source.path / "Settings" / "MobMerc.txt", "#\t[0]\n#\t[1]\n");

	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.rejected == 0);
	REQUIRE(result.snapshot.merchants.empty());

	bool skipped = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.file == "Settings/MobMerc.txt"
			&& report.status == "defaulted"
			&& report.message.find("empty merchant section") != std::string::npos)
			skipped = true;
	}

	REQUIRE(skipped);
}

TEST_CASE("the converter rejects more than 128 merchant sections",
	"[content][merchants][convert]")
{
	TempDir source;
	CopyFixture(source.path);

	std::string text;

	for (int i = 0; i < 129; ++i)
		text += "#\t[" + std::to_string(i) + "]\nMobName:\tLobo\n"
			"GenerateIndex:\t0\n";

	WriteFile(source.path / "Settings" / "MobMerc.txt", text);

	content::ConvertResult result;
	REQUIRE_FALSE(content::ConvertLegacy(source.path.string(), &result));

	bool capped = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.status == "rejected"
			&& report.message.find("more than 128") != std::string::npos)
			capped = true;
	}

	REQUIRE(capped);
}

TEST_CASE("verify reports a corrupted merchant stock",
	"[content][merchants][verify]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string merchants = ReadFile(out.path / "merchants.toml");
	REQUIRE(merchants.find("stock = 5") != std::string::npos);
	merchants.replace(merchants.find("stock = 5"), 9, "stock = 6");
	WriteFile(out.path / "merchants.toml", merchants);
	RefreshHash(out.path, "merchants.toml");

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(),
		&error));
	REQUIRE(error.find("merchants") != std::string::npos);
	REQUIRE(error.find("stock") != std::string::npos);
}

TEST_CASE("lint reports a missing merchant generator with the slot",
	"[content][merchants][lint]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string merchants = ReadFile(out.path / "merchants.toml");
	const std::string needle = "generate_index = 0";
	REQUIRE(merchants.find(needle) != std::string::npos);
	merchants.replace(merchants.find(needle), needle.size(),
		"generate_index = 99");
	WriteFile(out.path / "merchants.toml", merchants);
	RefreshHash(out.path, "merchants.toml");

	REQUIRE_FALSE(content::LintPackSet(out.path.string(), &error));
	REQUIRE(error.find("merchant[0]") != std::string::npos);
	REQUIRE(error.find("99") != std::string::npos);
}

TEST_CASE("lint warns when a merchant mob name is absent from the npc pack",
	"[content][merchants][lint]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string merchants = ReadFile(out.path / "merchants.toml");
	const std::string needle = "mob_name = \"Lobo\"";
	REQUIRE(merchants.find(needle) != std::string::npos);
	merchants.replace(merchants.find(needle), needle.size(),
		"mob_name = \"Ghost\"");
	WriteFile(out.path / "merchants.toml", merchants);
	RefreshHash(out.path, "merchants.toml");

	std::vector<std::string> warnings;
	REQUIRE(content::LintPackSet(out.path.string(), &error, &warnings));
	REQUIRE_FALSE(warnings.empty());

	bool named = false;

	for (const std::string &warning : warnings)
	{
		if (warning.find("merchant[0]") != std::string::npos
			&& warning.find("Ghost") != std::string::npos)
			named = true;
	}

	REQUIRE(named);
}

TEST_CASE("applying a merchant marks it active even on generator zero",
	"[content][merchants][apply]")
{
	content::MerchantEntry entry;
	entry.slot = 3;
	entry.mob_name = "Merc_Zakum";
	entry.generate_index = 0;
	entry.renew_seconds = 86400;
	entry.reborn_seconds = 3600;

	content::MerchantItem stocked;
	stocked.slot = 2;
	stocked.item.index = 5338;
	stocked.item.effects[0] = { 1, 2 };
	stocked.item.effects[1] = { 3, 4 };
	stocked.item.effects[2] = { 5, 6 };
	stocked.stock = 5;
	entry.items.push_back(stocked);

	STRUCT_MERC merc;
	std::memset(&merc, 0xFF, sizeof(merc));

	content::ApplyMerchantSpec(entry, &merc);

	REQUIRE(merc.Active == 1);
	REQUIRE(merc.GenerateIndex == 0);
	REQUIRE(std::strcmp(merc.MobName, "Merc_Zakum") == 0);
	REQUIRE(merc.RenewTime == 86400);
	REQUIRE(merc.RebornTime == 3600);
	REQUIRE(merc.Carry[2].sIndex == 5338);
	REQUIRE(merc.Carry[2].stEffect[0].cEffect == 1);
	REQUIRE(merc.Carry[2].stEffect[2].cValue == 6);
	REQUIRE(merc.MaxStock[2] == 5);
	REQUIRE(merc.Stock[2] == 5);
	REQUIRE(merc.Carry[0].sIndex == 0);
}
