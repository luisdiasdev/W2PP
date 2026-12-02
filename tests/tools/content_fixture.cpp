/*
 * Writes the legacy mob fixture tree used by the content and smoke tests.
 *
 * usage: content_fixture <legacy root>
 *
 * Produces npc/, Boss/, boss/, BaseSummon/, BaseMob/ and NPCGener.txt with a
 * small deterministic set of 816-byte STRUCT_MOB records. The output is stable
 * so re-running the tool does not churn the committed fixtures.
 */

#include "content/MobFile.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{

namespace fs = std::filesystem;

content::LegacyMobRecord MakeMob(const char *name, std::int32_t level,
	std::int32_t maxHp, std::int16_t str, std::int16_t equipIndex,
	std::uint8_t effect, std::uint8_t value, std::int16_t carryIndex)
{
	content::LegacyMobRecord record{};
	std::strncpy(record.mob_name, name, sizeof(record.mob_name) - 1);
	record.mob_class = 0;
	record.coin = level * 10;
	record.exp = level * 1000;
	record.current_score.level = level;
	record.current_score.ac = level;
	record.current_score.damage = level * 2;
	record.current_score.max_hp = maxHp;
	record.current_score.hp = maxHp;
	record.current_score.max_mp = level;
	record.current_score.mp = level;
	record.current_score.str = str;
	record.current_score.int_ = 5;
	record.current_score.dex = 6;
	record.current_score.con = 7;

	if (equipIndex != 0)
	{
		record.equip[0].index = equipIndex;
		record.equip[0].effect[0] = effect;
		record.equip[0].value[0] = value;
	}

	if (carryIndex != 0)
	{
		record.carry[5].index = carryIndex;
		record.carry[5].effect[0] = 1;
		record.carry[5].value[0] = 2;
	}

	return record;
}

void WriteMob(const fs::path &path, const content::LegacyMobRecord &record)
{
	fs::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(reinterpret_cast<const char *>(&record),
		sizeof(record));
}

void WriteText(const fs::path &path, const std::string &text)
{
	fs::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: content_fixture <legacy root>\n");
		return 2;
	}

	const fs::path root = argv[1];

	WriteMob(root / "npc" / "Lobo",
		MakeMob("Lobo", 10, 500, 10, 100, 2, 4, 200));
	WriteMob(root / "npc" / "Goblin",
		MakeMob("Goblin", 5, 120, 4, 101, 3, 5, 0));
	WriteMob(root / "npc" / "Kefra",
		MakeMob("Kefra", 30, 3000, 40, 358, 1, 9, 401));
	WriteMob(root / "npc" / "GATE",
		MakeMob("GATE", 1, 1, 1, 0, 0, 0, 0));

	const content::LegacyMobRecord vinha
		= MakeMob("Vinha", 50, 12000, 60, 219, 2, 7, 402);
	const content::LegacyMobRecord baphomet
		= MakeMob("Baphomet", 60, 20000, 80, 220, 2, 7, 403);

	// The same bytes in both spellings exercise the converter's merge path.
	WriteMob(root / "Boss" / "Vinha", vinha);
	WriteMob(root / "boss" / "Vinha", vinha);
	WriteMob(root / "boss" / "Baphomet", baphomet);

	const char *const summons[] =
	{
		"Condor", "Javali", "Lobo", "Urso", "Tigre", "Gorila",
		"Dragao_Negro", "Succubus", "Porco", "Javali_", "Porco", "Javali",
		"Lobo", "Dragao_menor", "Urso", "Dente_de_Sabre", "Sem_Sela_N",
		"Fantasma_N", "Leve_N", "Equip_N", "Andaluz_N", "Sem_Sela_B",
		"Fantasma_B", "Leve_B", "Equip_B", "Andaluz_B", "Fenrir", "Dragao",
		"FenrirSombra", "Tigre_de_Fogo", "Dragao_Vermelho", "Unicornio",
		"Pegasus", "Unisus", "Grifo", "Hipogrifo", "Grifo_Sangrento",
		"Svadilfire", "Sleipnir", "Pantera_Negra"
	};

	for (std::int32_t slot = 0; slot < 40; ++slot)
	{
		WriteMob(root / "BaseSummon" / summons[slot],
			MakeMob(summons[slot], 10 + slot, 100 + slot * 10,
				static_cast<std::int16_t>(slot), 0, 0, 0, 0));
	}

	WriteMob(root / "BaseMob" / "TK",
		MakeMob("TransKnight", 1, 100, 10, 0, 0, 0, 0));
	WriteMob(root / "BaseMob" / "FM",
		MakeMob("Foema", 1, 80, 5, 0, 0, 0, 0));
	WriteMob(root / "BaseMob" / "BM",
		MakeMob("BeastMaster", 1, 90, 7, 0, 0, 0, 0));
	WriteMob(root / "BaseMob" / "HT",
		MakeMob("Huntress", 1, 85, 6, 0, 0, 0, 0));

	const std::string spawns =
		"// fixture spawn generators\n"
		"#\t[   0]\n"
		"MinuteGenerate:\t5\n"
		"MaxNumMob:\t3\n"
		"MinGroup:\t1\n"
		"MaxGroup:\t2\n"
		"Leader:\tLobo\n"
		"Follower:\tGoblin\n"
		"RouteType:\t0\n"
		"Formation:\t0\n"
		"StartX:\t100\n"
		"StartY:\t200\n"
		"StartRange:\t5\n"
		"StartWait:\t10\n"
		"StartAction:\thello_start\n"
		"Segment1X:\t110\n"
		"Segment1Y:\t210\n"
		"Segment1Range:\t3\n"
		"Segment1Wait:\t4\n"
		"Segment1Action:\tsegment_one\n"
		"DestX:\t120\n"
		"DestY:\t220\n"
		"DestRange:\t1\n"
		"DestWait:\t2\n"
		"#\t[   1]\n"
		"MinuteGenerate:\t7\n"
		"MaxNumMob:\t1\n"
		"MinGroup:\t1\n"
		"MaxGroup:\t1\n"
		"Leader:\t0\n"
		"Follower:\t0\n"
		"#\t[   2]\n"
		"MinuteGenerate:\t9\n"
		"MaxNumMob:\t4\n"
		"MinGroup:\t2\n"
		"MaxGroup:\t3\n"
		"Leader:\tKefra\n"
		"Follower:\t0\n";

	WriteText(root / "NPCGener.txt", spawns);

	const std::string merchants =
		"// fixture mob merchants\n"
		"#\t[   0]\n"
		"MobName:\tLobo\n"
		"GenerateIndex:\t0\n"
		"RenewTime:\t86400\n"
		"RebornTime:\t86400\n"
		"Item_0:\t100 5 10 0 0 0 0 - 5\n";

	WriteText(root / "Settings" / "MobMerc.txt", merchants);

	std::printf("content fixture written to %s\n", root.string().c_str());
	return 0;
}
