/*
 * Mob, summon, base-mob and spawn pack tests: parsing, cross-references,
 * conversion and verification.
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
#include "content/Manifest.h"
#include "content/MobFile.h"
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

std::string MobPack(const std::string &body)
{
	return "[[mob]]\nnamespace = \"npc\"\nname = \"Lobo\"\n" + body + "\n";
}

std::string Fixture()
{
	return std::string(W2PP_SOURCE_DIR) + "/tests/fixtures/content/legacy";
}

struct TempDir
{
	TempDir()
	{
		static int counter = 0;
		path = std::filesystem::temp_directory_path()
			/ ("w2pp_mob_" + std::to_string(++counter));
		std::filesystem::create_directories(path);
	}

	~TempDir()
	{
		std::error_code code;
		std::filesystem::remove_all(path, code);
	}

	std::filesystem::path path;
};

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

} // namespace

TEST_CASE("the mob pack keeps sparse slots and round-trips", "[content][mobs]")
{
	const std::string text = MobPack(
		"[mob.score]\nlevel = 10\nac = 3\nmax_hp = 500\n"
		"[[mob.equip]]\nslot = 0\nitem = [100, 2, 4, 0, 0, 0, 0]\n"
		"[[mob.equip]]\nslot = 13\nitem = [101, 1, 2, 3, 4, 5, 6]\n"
		"[[mob.carry]]\nslot = 5\nitem = [200, 0, 0, 0, 0, 0, 0]\n"
		"[[mob.carry]]\nslot = 40\nitem = [201, 1, 1, 0, 0, 0, 0]\n");

	content::Snapshot snapshot = Parse(content::PackId::Mobs, text);
	REQUIRE(snapshot.has_mobs);
	REQUIRE(snapshot.mobs.size() == 1);

	const content::MobSpec &mob = snapshot.mobs[0].mob;
	REQUIRE(mob.name == "Lobo");
	REQUIRE(mob.mob_name == "Lobo");
	REQUIRE(mob.score.level == 10);
	REQUIRE(mob.score.ac == 3);
	REQUIRE(mob.score.max_hp == 500);
	REQUIRE(mob.equip.size() == 2);
	REQUIRE(mob.equip[0].slot == 0);
	REQUIRE(mob.equip[0].index == 100);
	REQUIRE(mob.equip[0].effects[0].effect == 2);
	REQUIRE(mob.equip[0].effects[0].value == 4);
	REQUIRE(mob.equip[1].slot == 13);
	REQUIRE(mob.carry.size() == 2);
	REQUIRE(mob.carry[0].slot == 5);
	REQUIRE(mob.carry[1].slot == 40);

	const content::SerializedPack serialized
		= content::SerializePack(content::PackId::Mobs, snapshot);
	content::Snapshot again = Parse(content::PackId::Mobs, serialized.text);
	REQUIRE(again.mobs.size() == 1);
	REQUIRE(again.mobs[0].mob.equip.size() == 2);
	REQUIRE(again.mobs[0].mob.carry[1].slot == 40);
	REQUIRE(again.mobs[0].mob.carry[1].index == 201);
}

TEST_CASE("the mob pack rejects duplicate keys, unknown namespaces and long names",
	"[content][mobs]")
{
	std::string error;

	REQUIRE(Parse(content::PackId::Mobs,
		MobPack("[mob.score]\nlevel = 1\n") + MobPack(
			"[mob.score]\nlevel = 2\n"), &error).mobs.empty());
	REQUIRE(error.find("duplicate mob key") != std::string::npos);

	REQUIRE(Parse(content::PackId::Mobs,
		"[[mob]]\nnamespace = \"quest\"\nname = \"Lobo\"\n[mob.score]\n",
		&error).mobs.empty());
	REQUIRE(error.find("npc, boss") != std::string::npos);

	REQUIRE(Parse(content::PackId::Mobs,
		"[[mob]]\nnamespace = \"npc\"\nname = \"ThisNameIsLonger\"\n"
		"[mob.score]\n", &error).mobs.empty());
	REQUIRE(error.find("too long") != std::string::npos);

	REQUIRE(Parse(content::PackId::Mobs,
		MobPack("[[mob.equip]]\nslot = 0\nitem = [100, 2, 4, 0, 0, 0, 0]\n"
			"[[mob.equip]]\nslot = 0\nitem = [101, 0, 0, 0, 0, 0, 0]\n"
			"[mob.score]\n"), &error).mobs.empty());
	REQUIRE(error.find("duplicate slot") != std::string::npos);

	REQUIRE(Parse(content::PackId::Mobs,
		MobPack("[[mob.equip]]\nslot = 16\nitem = [100, 0, 0, 0, 0, 0, 0]\n"
			"[mob.score]\n"), &error).mobs.empty());
	REQUIRE(error.find("0-15") != std::string::npos);

	REQUIRE(Parse(content::PackId::Mobs,
		MobPack("[[mob.equip]]\nslot = 0\nitem = [7000, 0, 0, 0, 0, 0, 0]\n"
			"[mob.score]\n"), &error).mobs.empty());
	REQUIRE(error.find("0-6499") != std::string::npos);

	REQUIRE(Parse(content::PackId::Mobs,
		MobPack("[mob.score]\nlevel = 10\nmerchant = 256\n"),
		&error).mobs.empty());
	REQUIRE(error.find("0-255") != std::string::npos);
}

TEST_CASE("the summon pack rejects bad slots and leaves gaps empty",
	"[content][summons]")
{
	content::Snapshot snapshot = Parse(content::PackId::Summons,
		"[[summon]]\nslot = 12\n[summon.mob]\nname = \"Lobo\"\n"
		"[summon.mob.score]\nlevel = 10\n");
	REQUIRE(snapshot.has_summons);
	REQUIRE(snapshot.summons.size() == 1);
	REQUIRE(snapshot.summons[0].slot == 12);
	REQUIRE(snapshot.summons[0].mob.name == "Lobo");
	REQUIRE(content::FindSummon(snapshot, 40) == nullptr);

	std::string error;
	REQUIRE(Parse(content::PackId::Summons,
		"[[summon]]\nslot = 0\n[summon.mob]\nname = \"A\"\n[summon.mob.score]\n"
		"[[summon]]\nslot = 0\n[summon.mob]\nname = \"B\"\n[summon.mob.score]\n",
		&error).summons.empty());
	REQUIRE(error.find("duplicate summon slot") != std::string::npos);

	REQUIRE(Parse(content::PackId::Summons,
		"[[summon]]\nslot = 50\n[summon.mob]\nname = \"A\"\n"
		"[summon.mob.score]\n", &error).summons.empty());
	REQUIRE(error.find("0-49") != std::string::npos);
}

TEST_CASE("the base-mob pack requires all four classes", "[content][base_mobs]")
{
	std::string all;

	for (int cls = 0; cls < 4; ++cls)
	{
		all += "[[base_mob]]\nclass = " + std::to_string(cls)
			+ "\n[base_mob.mob]\nmob_name = \"Class" + std::to_string(cls)
			+ "\"\n[base_mob.mob.score]\nlevel = 1\n";
	}

	content::Snapshot snapshot = Parse(content::PackId::BaseMobs, all);
	REQUIRE(snapshot.has_base_mobs);
	REQUIRE(snapshot.base_mobs.size() == 4);
	REQUIRE(snapshot.base_mobs[3].mob.mob_name == "Class3");

	std::string error;
	REQUIRE(Parse(content::PackId::BaseMobs,
		"[[base_mob]]\nclass = 0\n[base_mob.mob]\n[base_mob.mob.score]\n",
		&error).base_mobs.empty());
	REQUIRE(error.find("missing base class 1") != std::string::npos);

	REQUIRE(Parse(content::PackId::BaseMobs,
		"[[base_mob]]\nclass = 0\n[base_mob.mob]\n[base_mob.mob.score]\n"
		"[[base_mob]]\nclass = 0\n[base_mob.mob]\n[base_mob.mob.score]\n",
		&error).base_mobs.empty());
	REQUIRE(error.find("duplicate base class") != std::string::npos);
}

TEST_CASE("the spawn pack validates indices, segments, actions and references",
	"[content][spawns]")
{
	const std::string valid =
		"[[spawn]]\nindex = 397\nminute_generate = 5\nmax_mobs = 3\n"
		"min_group = 1\nmax_group = 2\nleader = \"Lobo\"\n"
		"follower = \"Goblin\"\n"
		"[[spawn.segment]]\nx = 1\ny = 2\nrange = 3\nwait = 4\n"
		"action = \"hi\"\n";

	content::Snapshot snapshot = Parse(content::PackId::Spawns, valid);
	REQUIRE(snapshot.has_spawns);
	REQUIRE(snapshot.spawns.size() == 1);
	REQUIRE(snapshot.spawns[0].index == 397);
	REQUIRE(snapshot.spawns[0].segments.size() == 1);
	REQUIRE(snapshot.spawns[0].segments[0].action == "hi");

	std::string error;
	REQUIRE(Parse(content::PackId::Spawns,
		valid + "[[spawn]]\nindex = 397\n", &error).spawns.empty());
	REQUIRE(error.find("duplicate spawn index") != std::string::npos);

	REQUIRE(Parse(content::PackId::Spawns,
		"[[spawn]]\nindex = 8192\n", &error).spawns.empty());
	REQUIRE(error.find("0-8191") != std::string::npos);

	std::string six = "[[spawn]]\nindex = 0\n";

	for (int i = 0; i < 6; ++i)
		six += "[[spawn.segment]]\nx = " + std::to_string(i) + "\n";

	REQUIRE(Parse(content::PackId::Spawns, six, &error).spawns.empty());
	REQUIRE(error.find("at most 5") != std::string::npos);

	const std::string longAction(80, 'a');
	REQUIRE(Parse(content::PackId::Spawns,
		"[[spawn]]\nindex = 0\n[[spawn.segment]]\naction = \"" + longAction
			+ "\"\n", &error).spawns.empty());
	REQUIRE(error.find("too long") != std::string::npos);

	content::Snapshot cross;
	content::Diagnostic diagnostic;
	REQUIRE(content::ParsePackText(content::PackId::Mobs,
		MobPack("[mob.score]\nlevel = 1\n"), "mobs.toml", &cross,
		&diagnostic));
	REQUIRE(content::ParsePackText(content::PackId::Spawns,
		"[[spawn]]\nindex = 397\nleader = \"Missing\"\n", "spawns.toml",
		&cross, &diagnostic));
	REQUIRE_FALSE(content::ValidateReferences(cross, &diagnostic));
	REQUIRE(diagnostic.Text().find("spawn[397]") != std::string::npos);
	REQUIRE(diagnostic.Text().find("Missing") != std::string::npos);
}

TEST_CASE("pack requirements split mob packs by process", "[content][mobs]")
{
	REQUIRE(content::RequiredFor(content::PackId::Mobs,
		content::Process::GameServer));
	REQUIRE(content::RequiredFor(content::PackId::Summons,
		content::Process::GameServer));
	REQUIRE(content::RequiredFor(content::PackId::Spawns,
		content::Process::GameServer));
	REQUIRE_FALSE(content::RequiredFor(content::PackId::Mobs,
		content::Process::DbServer));

	REQUIRE(content::RequiredFor(content::PackId::BaseMobs,
		content::Process::DbServer));
	REQUIRE_FALSE(content::RequiredFor(content::PackId::BaseMobs,
		content::Process::GameServer));

	content::Snapshot manifest;
	content::Diagnostic diagnostic;
	REQUIRE(content::ParseManifestText(
		"content_version = 1\n\n[[pack]]\nid = \"mobs\"\n"
		"file = \"mobs.toml\"\nrecords = 0\nsha256 = \""
			+ std::string(64, '0')
			+ "\"\nconsumers = [\"tmsrv\"]\n",
		"manifest.toml", &manifest, &diagnostic));
	REQUIRE(manifest.manifest.size() == 1);
	REQUIRE(manifest.manifest[0].id == content::PackId::Mobs);
}

TEST_CASE("the converter keeps generator index 397",
	"[content][spawns][convert]")
{
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "SkillData.csv", "Language.txt", "MobName.txt",
			"itemlist.csv", "extraitem.csv", "Settings", "npc", "Boss",
			"BaseSummon", "BaseMob" })
	{
		std::filesystem::copy(Fixture() + "/" + name, source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	std::string spawns;

	for (int index = 0; index <= 397; ++index)
		spawns += "#\t[ " + std::to_string(index) + "]\n"
			"MinuteGenerate:\t5\nLeader:\tLobo\n";

	WriteFile(source.path / "NPCGener.txt", spawns);

	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(source.path.string(), &result));
	REQUIRE(result.snapshot.spawns.size() == 398);
	REQUIRE(result.snapshot.spawns[397].index == 397);
	REQUIRE(result.snapshot.spawns[397].leader == "Lobo");

	// A pack may leave gaps; the index is what the runtime uses.
	content::Snapshot sparse = Parse(content::PackId::Spawns,
		"[[spawn]]\nindex = 3\nleader = \"Lobo\"\n"
		"[[spawn]]\nindex = 397\nleader = \"Lobo\"\n");
	REQUIRE(sparse.spawns.size() == 2);
	REQUIRE(sparse.spawns[0].index == 3);
	REQUIRE(sparse.spawns[1].index == 397);
}

TEST_CASE("the converter accepts the 756 and 920 byte legacy mob layouts",
	"[content][mobs][convert]")
{
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "SkillData.csv", "Language.txt", "MobName.txt",
			"itemlist.csv", "extraitem.csv", "Settings", "npc", "Boss",
			"BaseSummon", "BaseMob", "NPCGener.txt" })
	{
		std::filesystem::copy(Fixture() + "/" + name, source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	content::LegacyOldMobRecord old{};
	std::strncpy(old.mob_name, "OldMob", sizeof(old.mob_name) - 1);
	old.clan = 3;
	old.merchant = 1;
	old.guild = 7;
	old.mob_class = 2;
	old.quest = 9;
	old.coin = 500;
	old.exp = 22000;
	old.home_x = 10;
	old.home_y = 20;
	old.current_score.level = 77;
	old.current_score.ac = 88;
	old.current_score.damage = 99;
	old.current_score.reserved = 2;
	old.current_score.attack_run = 4;
	old.current_score.max_hp = 1234;
	old.current_score.max_mp = 56;
	old.current_score.hp = 1200;
	old.current_score.mp = 50;
	old.current_score.str = 11;
	old.current_score.int_ = 12;
	old.current_score.dex = 13;
	old.current_score.con = 14;
	old.current_score.special[0] = 1;
	old.current_score.special[3] = 4;
	old.equip[0].index = 100;
	old.equip[0].effect[0] = 2;
	old.equip[0].value[0] = 4;
	old.carry[5].index = 200;
	old.carry[6].index = 16000;
	old.learned_skill = 15;
	old.score_bonus = 1;
	old.special_bonus = 2;
	old.skill_bonus = 3;
	old.critical = 4;
	old.save_mana = 5;
	old.short_skill[0] = 6;
	old.short_skill[3] = 9;
	old.guild_level = 10;
	old.magic = 11;
	old.regen_hp = 12;
	old.regen_mp = 13;

	const std::string oldBytes(reinterpret_cast<const char *>(&old),
		sizeof(old));
	WriteFile(source.path / "npc" / "OldMob", oldBytes);
	WriteFile(source.path / "npc" / "ExtendedMob",
		oldBytes + std::string(164, '\0'));

	content::LegacyMobRecord negative{};
	std::strncpy(negative.mob_name, "NegExp", sizeof(negative.mob_name) - 1);
	negative.current_score.level = 1;
	negative.exp = -5;
	WriteFile(source.path / "npc" / "NegExp",
		std::string(reinterpret_cast<const char *>(&negative),
			sizeof(negative)));

	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(source.path.string(), &result));

	const content::MobEntry *negativeEntry
		= content::FindMob(result.snapshot, "npc", "NegExp");
	REQUIRE(negativeEntry != nullptr);
	REQUIRE(negativeEntry->mob.exp == 0);

	bool negativeReported = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.status == "defaulted"
			&& report.message.find("negative") != std::string::npos)
			negativeReported = true;
	}

	REQUIRE(negativeReported);

	for (const char *name : { "OldMob", "ExtendedMob" })
	{
		const content::MobEntry *entry
			= content::FindMob(result.snapshot, "npc", name);
		REQUIRE(entry != nullptr);
		REQUIRE(entry->mob.mob_name == name);
		REQUIRE(entry->mob.clan == 3);
		REQUIRE(entry->mob.guild == 7);
		REQUIRE(entry->mob.coin == 500);
		REQUIRE(entry->mob.exp == 22000);
		REQUIRE(entry->mob.spx == 10);
		REQUIRE(entry->mob.spy == 20);
		REQUIRE(entry->mob.score.level == 77);
		REQUIRE(entry->mob.score.ac == 88);
		REQUIRE(entry->mob.score.merchant == 2);
		REQUIRE(entry->mob.score.attack_run == 4);
		REQUIRE(entry->mob.score.max_hp == 1234);
		REQUIRE(entry->mob.score.special[3] == 4);
		REQUIRE(entry->mob.equip.size() == 1);
		REQUIRE(entry->mob.equip[0].index == 100);
		REQUIRE(entry->mob.equip[0].effects[0].value == 4);
		REQUIRE(entry->mob.carry.size() == 1);
		REQUIRE(entry->mob.carry[0].slot == 5);
		REQUIRE(entry->mob.learned_skill == 15);
		REQUIRE(entry->mob.magic == 11);
		REQUIRE(entry->mob.skill_bar[0] == 6);
		REQUIRE(entry->mob.skill_bar[3] == 9);
		REQUIRE(entry->mob.guild_level == 10);
		REQUIRE(entry->mob.regen_hp == 12);
	}
}

TEST_CASE("the converter rejects an unknown legacy mob size",
	"[content][mobs][convert]")
{
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "SkillData.csv", "Language.txt", "MobName.txt",
			"itemlist.csv", "extraitem.csv", "Settings", "npc", "Boss",
			"BaseSummon", "BaseMob", "NPCGener.txt" })
	{
		std::filesystem::copy(Fixture() + "/" + name, source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	WriteFile(source.path / "npc" / "Broken", std::string(800, '\0'));

	content::ConvertResult result;
	REQUIRE_FALSE(content::ConvertLegacy(source.path.string(), &result));

	bool named = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.status == "rejected" && report.file == "npc/Broken"
			&& report.message.find("expected 816") != std::string::npos)
			named = true;
	}

	REQUIRE(named);
}

TEST_CASE("a mob record applies every defined STRUCT_MOB field",
	"[content][mobs][apply]")
{
	content::Snapshot snapshot = Parse(content::PackId::Mobs, MobPack(
		"clan = 2\nmerchant = 3\nguild = 4\nclass = 1\nrsv = 5\nquest = 6\n"
		"coin = 700\nexp = 800\nspx = 9\nspy = 10\nlearned_skill = 11\n"
		"magic = 12\nscore_bonus = 13\nspecial_bonus = 14\n"
		"skill_bonus = 15\ncritical = 16\nsave_mana = 17\n"
		"skill_bar = [1, 2, 3, 4]\nguild_level = 18\nregen_hp = 19\n"
		"regen_mp = 20\nresist = [-1, 2, -3, 4]\n"
		"[mob.score]\nlevel = 21\nac = 22\ndamage = 23\nmax_hp = 500\n"
		"str = 10\nint = 11\ndex = 12\ncon = 13\nspecial = [1, 2, 3, 4]\n"
		"[[mob.equip]]\nslot = 13\nitem = [101, 1, 2, 3, 4, 5, 6]\n"
		"[[mob.carry]]\nslot = 40\nitem = [201, 7, 8, 9, 10, 11, 12]\n"));

	REQUIRE(snapshot.mobs.size() == 1);

	STRUCT_MOB mob;
	content::ApplyMobSpec(snapshot.mobs[0].mob, &mob);

	REQUIRE(std::string(mob.MobName) == "Lobo");
	REQUIRE(mob.Clan == 2);
	REQUIRE(mob.Merchant == 3);
	REQUIRE(mob.Guild == 4);
	REQUIRE(mob.Class == 1);
	REQUIRE(mob.Rsv == 5);
	REQUIRE(mob.Quest == 6);
	REQUIRE(mob.Coin == 700);
	REQUIRE(mob.Exp == 800);
	REQUIRE(mob.SPX == 9);
	REQUIRE(mob.SPY == 10);
	REQUIRE(mob.CurrentScore.Level == 21);
	REQUIRE(mob.BaseScore.Level == 21);
	REQUIRE(mob.CurrentScore.Special[3] == 4);
	REQUIRE(mob.Equip[13].sIndex == 101);
	REQUIRE(mob.Equip[13].stEffect[2].cValue == 6);
	REQUIRE(mob.Carry[40].sIndex == 201);
	REQUIRE(mob.Carry[40].stEffect[0].cEffect == 7);
	REQUIRE(mob.Carry[40].stEffect[2].cValue == 12);
	REQUIRE(mob.LearnedSkill == 11);
	REQUIRE(mob.Magic == 12);
	REQUIRE(mob.SkillBar[3] == 4);
	REQUIRE(mob.GuildLevel == 18);
	REQUIRE(mob.Resist[0] == -1);
	REQUIRE(mob.Resist[2] == -3);
	REQUIRE(mob.Equip[0].sIndex == 0);
	REQUIRE(mob.Carry[0].sIndex == 0);
}

TEST_CASE("the legacy mob fixture converts, verifies and lints",
	"[content][mobs][convert]")
{
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));
	REQUIRE(result.rejected == 0);

	const content::Snapshot &snapshot = result.snapshot;
	REQUIRE(snapshot.mobs.size() == 6);
	REQUIRE(snapshot.summons.size() == 40);
	REQUIRE(snapshot.base_mobs.size() == 4);
	REQUIRE(snapshot.spawns.size() == 3);

	const content::MobEntry *lobo = content::FindMob(snapshot, "npc", "Lobo");
	REQUIRE(lobo != nullptr);
	REQUIRE(lobo->mob.score.level == 10);
	REQUIRE(lobo->mob.equip.size() == 1);
	REQUIRE(lobo->mob.equip[0].index == 100);
	REQUIRE(lobo->mob.carry.size() == 1);
	REQUIRE(lobo->mob.carry[0].slot == 5);

	// The identical Boss/boss record is merged, not duplicated.
	REQUIRE(content::FindMob(snapshot, "boss", "Vinha") != nullptr);
	REQUIRE(snapshot.spawns[0].leader == "Lobo");
	REQUIRE(snapshot.spawns[0].segments.size() == 5);
	REQUIRE(snapshot.spawns[0].segments[4].x == 120);
	REQUIRE(snapshot.spawns[1].leader.empty());
	REQUIRE(snapshot.spawns[2].leader == "Kefra");

	TempDir out;
	std::string error;
	REQUIRE(content::WritePackSet(snapshot, out.path.string(), false, &error));
	REQUIRE(content::VerifyPackSet(Fixture(), out.path.string(), &error));
	REQUIRE(content::LintPackSet(out.path.string(), &error));
}

TEST_CASE("the converter reports a Boss/boss collision",
	"[content][mobs][convert]")
{
#ifdef _WIN32
	// Windows resolves Boss/ and boss/ to the same directory, so two spellings
	// cannot hold different bytes on this filesystem. The case-sensitive path
	// is covered by the Linux build.
	SUCCEED("Boss and boss share one directory on Windows");
	return;
#else
	TempDir source;

	for (const char *name : { "ItemEffect.h", "Guilds.txt", "InitItem.csv",
			"LevelItem.txt", "SkillData.csv", "Language.txt", "MobName.txt",
			"itemlist.csv", "extraitem.csv", "Settings", "npc", "Boss",
			"BaseSummon", "BaseMob", "NPCGener.txt" })
	{
		std::filesystem::copy(Fixture() + "/" + name, source.path / name,
			std::filesystem::copy_options::recursive
				| std::filesystem::copy_options::overwrite_existing);
	}

	std::filesystem::create_directories(source.path / "boss");

	content::MobSpec spec;
	spec.name = "Vinha";
	spec.mob_name = "Vinha";
	spec.score.level = 99;
	const content::LegacyMobRecord record = content::LegacyMobFromSpec(spec);
	WriteFile(source.path / "boss" / "Vinha",
		std::string(reinterpret_cast<const char *>(&record), sizeof(record)));

	content::ConvertResult result;
	REQUIRE_FALSE(content::ConvertLegacy(source.path.string(), &result));

	bool collision = false;

	for (const content::RecordReport &report : result.reports)
	{
		if (report.status == "rejected"
			&& report.message.find("collision") != std::string::npos)
			collision = true;
	}

	REQUIRE(collision);
#endif
}

TEST_CASE("verify reports a corrupted mob equipment slot and score",
	"[content][mobs][verify]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string mobs = ReadFile(out.path / "mobs.toml");
	const std::string equipment = "item = [220, 2, 7";
	REQUIRE(mobs.find(equipment) != std::string::npos);
	mobs.replace(mobs.find(equipment), equipment.size(), "item = [220, 2, 6");
	WriteFile(out.path / "mobs.toml", mobs);
	RefreshHash(out.path, "mobs.toml");

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(),
		&error));
	REQUIRE(error.find("mobs") != std::string::npos);
	REQUIRE(error.find("equip") != std::string::npos);

	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), true,
		&error));
	mobs = ReadFile(out.path / "mobs.toml");
	const std::string level = "level = 60";
	REQUIRE(mobs.find(level) != std::string::npos);
	mobs.replace(mobs.find(level), level.size(), "level = 61");
	WriteFile(out.path / "mobs.toml", mobs);
	RefreshHash(out.path, "mobs.toml");

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(),
		&error));
	REQUIRE(error.find("score.level") != std::string::npos);
}

TEST_CASE("verify reports a corrupted summon record and spawn segment",
	"[content][mobs][verify]")
{
	TempDir out;
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(Fixture(), &result));

	std::string error;
	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), false,
		&error));

	std::string summons = ReadFile(out.path / "summons.toml");
	const std::string hp = "max_hp = 100";
	REQUIRE(summons.find(hp) != std::string::npos);
	summons.replace(summons.find(hp), hp.size(), "max_hp = 101");
	WriteFile(out.path / "summons.toml", summons);
	RefreshHash(out.path, "summons.toml");

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(),
		&error));
	REQUIRE(error.find("summons") != std::string::npos);

	REQUIRE(content::WritePackSet(result.snapshot, out.path.string(), true,
		&error));
	std::string spawns = ReadFile(out.path / "spawns.toml");
	const std::string x = "x = 100";
	REQUIRE(spawns.find(x) != std::string::npos);
	spawns.replace(spawns.find(x), x.size(), "x = 101");
	WriteFile(out.path / "spawns.toml", spawns);
	RefreshHash(out.path, "spawns.toml");

	REQUIRE_FALSE(content::VerifyPackSet(Fixture(), out.path.string(),
		&error));
	REQUIRE(error.find("spawns") != std::string::npos);
	REQUIRE(error.find("segment") != std::string::npos);
}
