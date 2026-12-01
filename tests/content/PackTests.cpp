/*
 * Typed pack validation and expansion tests.
 */

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "content/Packs.h"
#include "content/Serialize.h"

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

const char *const kRates = R"([sanctification]
po = [100,100,100,85,70,40,10,0,0,0,0,0]
pl = [100,100,100,100,100,80,70,70,50,60,0,0]
po_grade = [1,1,1,1,1]
pl_grade = [1,1,1,1,1]

[quests]
exp = [[1000,500],[2000,1000],[3000,1500],[4000,2000],[5000,2500]]
coin = [2000,4000,6000,8000,10000]
level = [[39,115,39,115],[115,190,115,190],[190,265,190,265],[265,320,265,320],[320,350,320,350]]

[composition]
tiny_base = 15
shany_base = 35
ailyn_base = 10
agatha_base = 15
ehre = [0,100,100,40,10,10,100,100,100,100]
odin = [0,35,100,40,10,10,100,100,100,100,100,100]
item_sanc = [1,2,3,4,5,6,7,8,9,12,15]
item_sanc_minus = [2,3,4,5]
anvil_chance = [2,4,10]
)";

} // namespace

TEST_CASE("effects reject unknown fields, duplicate ids and name collisions",
	"[content][packs]")
{
	std::string error;

	REQUIRE(Parse(content::PackId::Effects,
		"[[effect]]\nid = 1\nname = \"A\"\nbogus = 1\n", &error).effects.empty());
	REQUIRE(error.find("unknown field") != std::string::npos);

	REQUIRE(Parse(content::PackId::Effects,
		"[[effect]]\nid = 1\nname = \"A\"\n[[effect]]\nid = 1\nname = \"B\"\n",
		&error).effects.empty());
	REQUIRE(error.find("duplicate effect id") != std::string::npos);

	REQUIRE(Parse(content::PackId::Effects,
		"[[effect]]\nid = 1\nname = \"A\"\n[[effect]]\nid = 2\nname = \"A\"\n",
		&error).effects.empty());
	REQUIRE(error.find("duplicate effect name") != std::string::npos);

	REQUIRE(Parse(content::PackId::Effects,
		"[[effect]]\nid = 200\nname = \"A\"\n", &error).effects.empty());
	REQUIRE(error.find("0-127") != std::string::npos);

	REQUIRE(Parse(content::PackId::Effects,
		"[[effect]]\nid = 1\n", &error).effects.empty());
	REQUIRE(error.find("missing required field") != std::string::npos);
}

TEST_CASE("guild names normalize one name and reject bad keys",
	"[content][packs][guilds]")
{
	content::Snapshot snapshot = Parse(content::PackId::Guilds,
		"[[guild]]\ngroup = 0\nserver = 0\nguild = 1\n"
		"names = [\"Knights\", \"Keepers\"]\n", nullptr);

	REQUIRE(snapshot.has_guilds);
	REQUIRE(snapshot.guilds.size() == 1);
	REQUIRE(snapshot.guilds[0].names[0] == "Knights");
	REQUIRE(snapshot.guilds[0].names[1] == "Keepers");
	REQUIRE(snapshot.guilds[0].names[2].empty());

	std::string error;

	REQUIRE(Parse(content::PackId::Guilds,
		"[[guild]]\ngroup = 10\nserver = 0\nguild = 1\nnames = [\"A\"]\n",
		&error).guilds.empty());
	REQUIRE(error.find("0-9") != std::string::npos);

	REQUIRE(Parse(content::PackId::Guilds,
		"[[guild]]\ngroup = 0\nserver = 0\nguild = 1\nnames = [\"A\"]\n"
		"[[guild]]\ngroup = 0\nserver = 0\nguild = 1\nnames = [\"B\"]\n",
		&error).guilds.empty());
	REQUIRE(error.find("duplicate guild key") != std::string::npos);

	REQUIRE(Parse(content::PackId::Guilds,
		"[[guild]]\ngroup = 0\nserver = 0\nguild = 1\n"
		"names = [\"ThisNameIsTooLong\"]\n", &error).guilds.empty());
	REQUIRE(error.find("too long") != std::string::npos);
}

TEST_CASE("rates reject an out-of-range value and accept the default pack",
	"[content][packs][rates]")
{
	content::Snapshot snapshot = Parse(content::PackId::Rates, kRates, nullptr);
	REQUIRE(snapshot.has_rates);

	std::string text = kRates;
	const std::string needle = "po = [100";
	text.replace(text.find(needle), needle.size(), "po = [101");

	std::string error;
	REQUIRE(Parse(content::PackId::Rates, text, &error).rates.po[0] == 0);
	REQUIRE(error.find("0-100") != std::string::npos);
}

TEST_CASE("initial items enforce the 256-record cap and key ranges",
	"[content][packs][init]")
{
	std::string text;

	for (int i = 0; i < 257; ++i)
	{
		text += "[[item]]\nordinal = " + std::to_string(i) + "\nindex = 100\n"
			"x = 1\ny = 2\nrotate = 0\n";
	}

	std::string error;
	REQUIRE(Parse(content::PackId::InitItems, text, &error).init_items.empty());
	REQUIRE(error.find("at most 256") != std::string::npos);

	content::Snapshot snapshot = Parse(content::PackId::InitItems,
		"[[item]]\nordinal = 0\nindex = 100\nx = 1\ny = 2\nrotate = 0\n",
		nullptr);
	REQUIRE(snapshot.init_items.size() == 1);
	REQUIRE(snapshot.init_items[0].index == 100);
}

TEST_CASE("level items expand the all-class and all-build selectors",
	"[content][packs][level]")
{
	content::Snapshot snapshot = Parse(content::PackId::LevelItems, R"(
[[level_item]]
class = 4
build = 4
level = 10
item = { index = 500, effects = [[1,5],[2,6],[3,7]] }
)");

	REQUIRE(snapshot.level_items.size() == 1);

	const content::LevelItemMatrix matrix
		= content::ExpandLevelItems(snapshot.level_items);

	for (int cls = 0; cls < 4; ++cls)
	{
		for (int build = 0; build < 4; ++build)
			REQUIRE(matrix[cls][build][10].index == 500);
	}

	std::string error;
	REQUIRE(Parse(content::PackId::LevelItems, R"(
[[level_item]]
class = 0
build = 0
level = 400
item = { index = 500 }
)", &error).level_items.empty());
	REQUIRE(error.find("0-399") != std::string::npos);
}

TEST_CASE("castle quests preserve prize slots and the experience mapping",
	"[content][packs][castle]")
{
	content::Snapshot snapshot = Parse(content::PackId::CastleQuests, R"(
[[quest]]
id = 0
exp_prize = [0,1000,2000,3000,3000,0]
party_prize = true
prizes = [
  { slot = 3, item = { index = 401 } },
  { slot = 0, item = { index = 400, effects = [[1,5]] } },
]
)");

	REQUIRE(snapshot.castle_quests.size() == 1);
	const content::CastleQuestEntry &quest = snapshot.castle_quests[0];
	REQUIRE(quest.party_prize);
	REQUIRE(quest.exp_prize[3] == 3000);
	REQUIRE(quest.exp_prize[4] == 3000);
	REQUIRE(quest.prizes.size() == 2);
	REQUIRE(quest.prizes[0].slot == 0);
	REQUIRE(quest.prizes[1].slot == 3);

	std::string error;
	REQUIRE(Parse(content::PackId::CastleQuests,
		"[[quest]]\nid = 0\nexp_prize = [0,0,0,0,0,0]\nparty_prize = false\n"
		"prizes = [{ slot = 64, item = { index = 1 } }]\n",
		&error).castle_quests.empty());
	REQUIRE(error.find("0-63") != std::string::npos);
}

TEST_CASE("pack serialization is deterministic and sorted by stable key",
	"[content][serialize]")
{
	content::Snapshot snapshot;
	snapshot.has_effects = true;
	snapshot.effects.push_back({ 3, "C" });
	snapshot.effects.push_back({ 1, "A" });
	snapshot.effects.push_back({ 2, "B" });

	const content::SerializedPack first
		= content::SerializePack(content::PackId::Effects, snapshot);
	const content::SerializedPack second
		= content::SerializePack(content::PackId::Effects, snapshot);

	REQUIRE(first.text == second.text);
	REQUIRE(first.records == 3);
	REQUIRE(first.text.find("id = 1") < first.text.find("id = 2"));
	REQUIRE(first.text.find("id = 2") < first.text.find("id = 3"));
}
