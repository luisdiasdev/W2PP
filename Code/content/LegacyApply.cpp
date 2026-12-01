#include "LegacyApply.h"

#include "Basedef.h"

#include <cstring>

namespace content
{
namespace
{

bool Check(const Snapshot &snapshot, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!snapshot.has_effects || !snapshot.has_guilds
		|| !snapshot.has_init_items)
	{
		if (error != nullptr)
			*error = "content snapshot is incomplete";

		return false;
	}

	return true;
}

void ApplyEffects(const Snapshot &snapshot)
{
	for (int i = 0; i < MAX_EFFECTINDEX; ++i)
		EffectNameTable[i][0] = 0;

	for (const EffectEntry &effect : snapshot.effects)
	{
		if (effect.id < 0 || effect.id >= MAX_EFFECTINDEX)
			continue;

		std::strncpy(EffectNameTable[effect.id], effect.name.c_str(),
			sizeof(EffectNameTable[effect.id]) - 1);
		EffectNameTable[effect.id][sizeof(EffectNameTable[effect.id]) - 1] = 0;
	}
}

void ApplyInitItems(const Snapshot &snapshot)
{
	std::memset(g_pInitItem, 0, sizeof(g_pInitItem));
	g_dwInitItem = 0;

	for (const InitItemEntry &item : snapshot.init_items)
	{
		if (g_dwInitItem < 0 || g_dwInitItem >= MAX_INITITEM)
			break;

		g_pInitItem[g_dwInitItem].PosX = static_cast<short>(item.x);
		g_pInitItem[g_dwInitItem].PosY = static_cast<short>(item.y);
		g_pInitItem[g_dwInitItem].ItemIndex = static_cast<short>(item.index);
		g_pInitItem[g_dwInitItem].Rotate = static_cast<short>(item.rotate);
		++g_dwInitItem;
	}
}

void ApplyRates(const Snapshot &snapshot)
{
	if (!snapshot.has_rates)
		return;

	const RatesData &rates = snapshot.rates;

	for (int i = 0; i < 12; ++i)
	{
		g_pSancRate[0][i] = rates.po[i];
		g_pSancRate[1][i] = rates.pl[i];
	}

	for (int i = 0; i < 5; ++i)
	{
		g_pSancGrade[0][i] = rates.po_grade[i];
		g_pSancGrade[1][i] = rates.pl_grade[i];
	}

	for (int i = 0; i < 10; ++i)
		g_pEhreRate[i] = rates.ehre[i];

	for (int i = 0; i < 12; ++i)
		g_pOdinRate[i] = rates.odin[i];

	for (int i = 0; i < 11; ++i)
		g_pItemSancRate12[i] = rates.item_sanc[i];

	for (int i = 0; i < 4; ++i)
		g_pItemSancRate12Minus[i] = rates.item_sanc_minus[i];

	for (int i = 0; i < 3; ++i)
		g_pAnctChance[i] = rates.anvil_chance[i];

	g_pTinyBase = rates.tiny_base;
	g_pShanyBase = rates.shany_base;
	g_pAilynBase = rates.ailyn_base;
	g_pAgathaBase = rates.agatha_base;
}

void ApplyServerGuilds(const Snapshot &snapshot)
{
	std::memset(g_pGuildName, 0, sizeof(g_pGuildName));

	for (const GuildEntry &guild : snapshot.guilds)
	{
		if (guild.group < 0 || guild.group >= MAX_SERVERGROUP
			|| guild.server < 0 || guild.server >= 16 || guild.guild < 0
			|| guild.guild >= MAX_GUILD)
			continue;

		std::strncpy(g_pGuildName[guild.group][guild.server][guild.guild],
			guild.names[0].c_str(), GUILDNAME_LENGTH - 1);
	}
}

void ApplyClientTable(const Snapshot &snapshot, int group)
{
	std::memset(g_pClientGuildName, 0, sizeof(g_pClientGuildName));

	if (group < 0)
	{
		CurrentClientGuild = -1;
		return;
	}

	for (const GuildEntry &guild : snapshot.guilds)
	{
		if (guild.group != group || guild.server < 0 || guild.server >= 16
			|| guild.guild < 0 || guild.guild >= MAX_GUILD)
			continue;

		for (int i = 0; i < 4; ++i)
		{
			std::strncpy(g_pClientGuildName[guild.server][guild.guild][i],
				guild.names[i].c_str(), GUILDNAME_LENGTH - 1);
		}
	}

	CurrentClientGuild = group;
}

} // namespace

bool ApplyShared(const Snapshot &snapshot, std::string *error)
{
	if (!Check(snapshot, error))
		return false;

	ApplyEffects(snapshot);
	ApplyRates(snapshot);
	ApplyInitItems(snapshot);
	ApplyServerGuilds(snapshot);
	ApplyClientTable(snapshot, CurrentClientGuild);
	return true;
}

bool ApplyGuilds(const Snapshot &snapshot, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!snapshot.has_guilds)
	{
		if (error != nullptr)
			*error = "content snapshot has no guild pack";

		return false;
	}

	ApplyServerGuilds(snapshot);
	ApplyClientTable(snapshot, CurrentClientGuild);
	return true;
}

bool ApplyClientGuilds(const Snapshot &snapshot, int group, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!snapshot.has_guilds)
	{
		if (error != nullptr)
			*error = "content snapshot has no guild pack";

		return false;
	}

	ApplyClientTable(snapshot, group);
	return true;
}

} // namespace content
