/*
 * Legacy apply tests: the validated snapshot reaches the shared globals.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <string>

#include "Basedef.h"
#include "content/LegacyApply.h"

namespace
{

content::Snapshot Snapshot()
{
	content::Snapshot snapshot;
	snapshot.has_effects = true;
	snapshot.has_guilds = true;
	snapshot.has_init_items = true;
	snapshot.has_rates = true;

	snapshot.effects.push_back({ 2, "EF_DAMAGE" });

	content::GuildEntry guild;
	guild.group = 0;
	guild.server = 0;
	guild.guild = 5;
	guild.names = { "Knights", "Keepers", "", "" };
	snapshot.guilds.push_back(guild);

	snapshot.init_items.push_back({ 0, 400, 11, 12, 2 });

	snapshot.rates.po[0] = 71;
	snapshot.rates.pl[0] = 81;
	snapshot.rates.po_grade[0] = 2;
	snapshot.rates.pl_grade[4] = 4;
	snapshot.rates.coin[0] = 12345;
	snapshot.rates.ehre[1] = 55;
	snapshot.rates.odin[4] = 30;
	snapshot.rates.item_sanc_minus[0] = 9;
	snapshot.rates.anvil_chance[0] = 3;
	snapshot.rates.tiny_base = 20;
	snapshot.rates.shany_base = 40;
	snapshot.rates.ailyn_base = 12;
	snapshot.rates.agatha_base = 18;

	return snapshot;
}

} // namespace

TEST_CASE("applying a snapshot fills effects, guilds, items and rates",
	"[content][apply]")
{
	const content::Snapshot snapshot = Snapshot();
	CurrentClientGuild = 0;

	std::string error;
	REQUIRE(content::ApplyShared(snapshot, &error));

	REQUIRE(std::strcmp(EffectNameTable[2], "EF_DAMAGE") == 0);
	REQUIRE(std::strcmp(g_pGuildName[0][0][5], "Knights") == 0);
	REQUIRE(std::strcmp(g_pClientGuildName[0][5][0], "Knights") == 0);
	REQUIRE(std::strcmp(g_pClientGuildName[0][5][1], "Keepers") == 0);
	REQUIRE(g_pClientGuildName[0][5][2][0] == 0);

	REQUIRE(g_dwInitItem == 1);
	REQUIRE(g_pInitItem[0].ItemIndex == 400);
	REQUIRE(g_pInitItem[0].PosX == 11);
	REQUIRE(g_pInitItem[0].PosY == 12);
	REQUIRE(g_pInitItem[0].Rotate == 2);

	REQUIRE(g_pSancRate[0][0] == 71);
	REQUIRE(g_pSancRate[1][0] == 81);
	REQUIRE(g_pSancGrade[0][0] == 2);
	REQUIRE(g_pSancGrade[1][4] == 4);
	REQUIRE(g_pEhreRate[1] == 55);
	REQUIRE(g_pOdinRate[4] == 30);
	REQUIRE(g_pItemSancRate12Minus[0] == 9);
	REQUIRE(g_pAnctChance[0] == 3);
	REQUIRE(g_pTinyBase == 20);
	REQUIRE(g_pShanyBase == 40);
	REQUIRE(g_pAilynBase == 12);
	REQUIRE(g_pAgathaBase == 18);
}

TEST_CASE("a guild reload swaps the client table for the selected group",
	"[content][apply][reload]")
{
	content::Snapshot snapshot = Snapshot();
	snapshot.guilds[0].names[0] = "Renamed";

	CurrentClientGuild = 0;
	std::string error;
	REQUIRE(content::ApplyGuilds(snapshot, &error));

	REQUIRE(std::strcmp(g_pGuildName[0][0][5], "Renamed") == 0);
	REQUIRE(std::strcmp(g_pClientGuildName[0][5][0], "Renamed") == 0);

	// A snapshot without guilds is rejected and leaves the previous names.
	content::Snapshot invalid = snapshot;
	invalid.has_guilds = false;
	REQUIRE_FALSE(content::ApplyGuilds(invalid, &error));
	REQUIRE(std::strcmp(g_pGuildName[0][0][5], "Renamed") == 0);
}
