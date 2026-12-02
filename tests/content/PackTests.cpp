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

TEST_CASE("items validate the index, name width and effect range",
	"[content][packs][items]")
{
	content::Snapshot snapshot = Parse(content::PackId::Items, R"(
[[item]]
index = 1
name = "Sword"
mesh = 1
texture = 2
req = [1,2,3,4,5]
effects = [[2,3]]
price = 10
unique = 1
pos = 2
extra = 3
grade = 4
)");

	REQUIRE(snapshot.has_items);
	REQUIRE(snapshot.items.size() == 1);
	REQUIRE(snapshot.items[0].name == "Sword");
	REQUIRE(snapshot.items[0].req[4] == 5);
	REQUIRE(snapshot.items[0].effects[0].effect == 2);
	REQUIRE(snapshot.items[0].effects[0].value == 3);

	std::string error;
	REQUIRE(Parse(content::PackId::Items,
		"[[item]]\nindex = 1\nname = \"A\"\nmesh = 1\ntexture = 2\n"
		"req = [0,0,0,0,0]\nprice = 1\nunique = 0\npos = 0\nextra = 0\n"
		"grade = 0\n[[item]]\nindex = 1\nname = \"B\"\nmesh = 1\n"
		"texture = 2\nreq = [0,0,0,0,0]\nprice = 1\nunique = 0\npos = 0\n"
		"extra = 0\ngrade = 0\n", &error).items.empty());
	REQUIRE(error.find("duplicate item index") != std::string::npos);

	REQUIRE(Parse(content::PackId::Items,
		"[[item]]\nindex = 1\nname = \"" + std::string(64, 'A')
			+ "\"\nmesh = 1\ntexture = 2\nreq = [0,0,0,0,0]\nprice = 1\n"
			"unique = 0\npos = 0\nextra = 0\ngrade = 0\n",
		&error).items.empty());
	REQUIRE(error.find("too long") != std::string::npos);

	REQUIRE(Parse(content::PackId::Items,
		"[[item]]\nindex = 1\nname = \"A\"\nmesh = 1\ntexture = 2\n"
		"req = [0,0,0,0,0]\neffects = [[128,1]]\nprice = 1\nunique = 0\n"
		"pos = 0\nextra = 0\ngrade = 0\n", &error).items.empty());
	REQUIRE(error.find("0-127") != std::string::npos);

	content::Snapshot encoded = Parse(content::PackId::Items, R"(
[[item]]
index = 1
name = "\u00E9"
mesh = 1
texture = 2
req = [0,0,0,0,0]
price = 1
unique = 0
pos = 0
extra = 0
grade = 0
)");
	REQUIRE(encoded.items.size() == 1);
	REQUIRE(encoded.items[0].name == std::string(1, static_cast<char>(0xE9)));
}

TEST_CASE("item short fields preserve signed legacy values",
	"[content][packs][items]")
{
	const std::string text = R"(
[[item]]
index = 290
name = "Legend_Black_Cape"
mesh = -1
texture = 27
req = [0,0,0,0,0]
effects = [[4,2000]]
price = 0
unique = -1
pos = -32768
extra = -2
grade = -3
)";

	content::Snapshot snapshot = Parse(content::PackId::Items, text);
	REQUIRE(snapshot.items.size() == 1);
	REQUIRE(snapshot.items[0].mesh == -1);
	REQUIRE(snapshot.items[0].pos == -32768);
	REQUIRE(snapshot.items[0].unique == -1);
	REQUIRE(snapshot.items[0].extra == -2);
	REQUIRE(snapshot.items[0].grade == -3);
	REQUIRE(snapshot.items[0].effects[0].value == 2000);

	const content::SerializedPack serialized
		= content::SerializePack(content::PackId::Items, snapshot);
	content::Snapshot reparsed = Parse(content::PackId::Items,
		serialized.text);
	REQUIRE(reparsed.items.size() == 1);
	REQUIRE(reparsed.items[0].pos == -32768);
	REQUIRE(reparsed.items[0].effects[0].value == 2000);

	std::string error;
	REQUIRE(Parse(content::PackId::Items,
		"[[item]]\nindex = 1\nname = \"A\"\nmesh = 1\ntexture = 2\n"
		"req = [0,0,0,0,0]\nprice = 1\nunique = 0\npos = -32769\n"
		"extra = 0\ngrade = 0\n", &error).items.empty());
	REQUIRE(error.find("-32768") != std::string::npos);
}

TEST_CASE("skills require six action values and a valid index",
	"[content][packs][skills]")
{
	const std::string body = R"(
[[skill]]
index = 1
skill_point = 10
target_type = 0
mana = 5
delay = 1
range = 2
instance_type = 1
instance_value = 100
tick_type = 0
tick_value = 0
affect_type = 0
affect_value = 0
affect_time = 2
action = [1,2,3,4,5,6]
instance_attribute = 0
tick_attribute = 0
aggressive = 0
max_target = 1
party = 0
affect_resist = 0
passive = 0
)";

	content::Snapshot snapshot = Parse(content::PackId::Skills, body);
	REQUIRE(snapshot.has_skills);
	REQUIRE(snapshot.skills.size() == 1);
	REQUIRE(snapshot.skills[0].action[5] == 6);

	std::string error;
	REQUIRE(Parse(content::PackId::Skills, body + body, &error).skills.empty());
	REQUIRE(error.find("duplicate skill index") != std::string::npos);

	std::string wrongAction = body;
	wrongAction.replace(wrongAction.find("[1,2,3,4,5,6]"), 13, "[1,2,3]");
	REQUIRE(Parse(content::PackId::Skills, wrongAction, &error).skills.empty());
	REQUIRE(error.find("expected 6") != std::string::npos);

	std::string wrongIndex = body;
	wrongIndex.replace(wrongIndex.find("index = 1"), 9, "index = 250");
	REQUIRE(Parse(content::PackId::Skills, wrongIndex, &error).skills.empty());
	REQUIRE(error.find("0-249") != std::string::npos);
}

TEST_CASE("messages and mob names reject duplicates and long text",
	"[content][packs][text]")
{
	content::Snapshot messages = Parse(content::PackId::Messages,
		"[[message]]\nid = 2\ntext = \"Hi\"\n");
	REQUIRE(messages.has_messages);
	REQUIRE(messages.messages.size() == 1);
	REQUIRE(messages.messages[0].id == 2);

	std::string error;
	REQUIRE(Parse(content::PackId::Messages,
		"[[message]]\nid = 2\ntext = \"A\"\n[[message]]\nid = 2\ntext = \"B\"\n",
		&error).messages.empty());
	REQUIRE(error.find("duplicate message id") != std::string::npos);

	REQUIRE(Parse(content::PackId::Messages,
		"[[message]]\nid = 2\ntext = \"" + std::string(128, 'A') + "\"\n",
		&error).messages.empty());
	REQUIRE(error.find("too long") != std::string::npos);

	content::Snapshot names = Parse(content::PackId::MobNames,
		"[[mob_name]]\nid = 0\nname = \"Slime\"\ndisplay = \"Slime\"\n");
	REQUIRE(names.has_mob_names);
	REQUIRE(names.mob_names[0].display == "Slime");

	REQUIRE(Parse(content::PackId::MobNames,
		"[[mob_name]]\nid = 0\nname = \"A\"\ndisplay = \"B\"\n"
		"[[mob_name]]\nid = 0\nname = \"C\"\ndisplay = \"D\"\n",
		&error).mob_names.empty());
	REQUIRE(error.find("duplicate mob-name id") != std::string::npos);

	REQUIRE(Parse(content::PackId::MobNames,
		"[[mob_name]]\nid = 0\nname = \"" + std::string(16, 'A')
			+ "\"\ndisplay = \"B\"\n", &error).mob_names.empty());
	REQUIRE(error.find("long") != std::string::npos);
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
