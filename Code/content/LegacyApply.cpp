#include "LegacyApply.h"

#include "Basedef.h"

#include <cstdint>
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
		|| !snapshot.has_init_items || !snapshot.has_items
		|| !snapshot.has_skills)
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

void ApplyItems(const Snapshot &snapshot)
{
	std::memset(g_pItemList, 0, sizeof(g_pItemList));

	for (const ItemEntry &item : snapshot.items)
	{
		if (item.index < 0 || item.index >= MAX_ITEMLIST)
			continue;

		STRUCT_ITEMLIST &target = g_pItemList[item.index];

		std::strncpy(target.Name, item.name.c_str(),
			sizeof(target.Name) - 1);
		target.Name[sizeof(target.Name) - 1] = 0;
		target.IndexMesh = static_cast<short>(item.mesh);
		target.IndexTexture = static_cast<short>(item.texture);
		target.IndexVisualEffect = static_cast<short>(item.visual_effect);
		target.ReqLvl = static_cast<short>(item.req[0]);
		target.ReqStr = static_cast<short>(item.req[1]);
		target.ReqInt = static_cast<short>(item.req[2]);
		target.ReqDex = static_cast<short>(item.req[3]);
		target.ReqCon = static_cast<short>(item.req[4]);
		target.Price = item.price;
		target.nUnique = static_cast<short>(item.unique);
		target.nPos = static_cast<short>(item.pos);
		target.Extra = static_cast<short>(item.extra);
		target.Grade = static_cast<short>(item.grade);

		for (int i = 0; i < MAX_STATICEFFECT; ++i)
		{
			target.stEffect[i].sEffect
				= static_cast<short>(item.effects[i].effect);
			target.stEffect[i].sValue
				= static_cast<short>(item.effects[i].value);
		}
	}
}

void ApplySkills(const Snapshot &snapshot)
{
	std::memset(g_pSpell, 0, sizeof(g_pSpell));

	for (const SkillEntry &skill : snapshot.skills)
	{
		if (skill.index < 0 || skill.index >= MAX_SKILLINDEX)
			continue;

		STRUCT_SPELL &target = g_pSpell[skill.index];
		target.SkillPoint = skill.skill_point;
		target.TargetType = skill.target_type;
		target.ManaSpent = skill.mana;
		target.Delay = skill.delay;
		target.Range = skill.range;
		target.InstanceType = skill.instance_type;
		target.InstanceValue = skill.instance_value;
		target.TickType = skill.tick_type;
		target.TickValue = skill.tick_value;
		target.AffectType = skill.affect_type;
		target.AffectValue = skill.affect_value;
		target.AffectTime = skill.affect_time;
		target.InstanceAttribute = skill.instance_attribute;
		target.TickAttribute = skill.tick_attribute;
		target.Aggressive = skill.aggressive;
		target.MaxTarget = skill.max_target;
		target.bParty = skill.party;
		target.AffectResist = skill.affect_resist;
		target.Passive = skill.passive;

		for (int i = 0; i < 8; ++i)
		{
			target.Act[i] = i < kSkillActions
				? static_cast<unsigned char>(skill.action[i]) : 0;
		}
	}
}

void ApplyMessages(const Snapshot &snapshot)
{
	std::memset(g_pMessageStringTable, 0, sizeof(g_pMessageStringTable));

	for (const MessageEntry &message : snapshot.messages)
	{
		if (message.id < 0 || message.id >= MAX_STRING)
			continue;

		std::strncpy(g_pMessageStringTable[message.id], message.text.c_str(),
			sizeof(g_pMessageStringTable[message.id]) - 1);
		g_pMessageStringTable[message.id][
			sizeof(g_pMessageStringTable[message.id]) - 1] = 0;
	}
}

void ApplyMobNames(const Snapshot &snapshot)
{
	std::memset(g_pEnglish, 0, sizeof(g_pEnglish));

	for (const MobNameEntry &entry : snapshot.mob_names)
	{
		if (entry.id < 0 || entry.id >= MAX_ENGLISH)
			continue;

		std::strncpy(g_pEnglish[entry.id][0], entry.name.c_str(),
			NAME_LENGTH - 1);
		std::strncpy(g_pEnglish[entry.id][1], entry.display.c_str(),
			NAME_LENGTH - 1);
		std::strncpy(g_pEnglish[entry.id][2], entry.name.c_str(),
			NAME_LENGTH - 1);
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
{	std::memset(g_pClientGuildName, 0, sizeof(g_pClientGuildName));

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

void CopyScore(const MobScore &source, STRUCT_SCORE *target)
{
	std::memset(target, 0, sizeof(*target));
	target->Level = source.level;
	target->Ac = source.ac;
	target->Damage = source.damage;
	target->Merchant = static_cast<unsigned char>(source.merchant);
	target->AttackRun = static_cast<unsigned char>(source.attack_run);
	target->Direction = static_cast<unsigned char>(source.direction);
	target->ChaosRate = static_cast<unsigned char>(source.chaos_rate);
	target->MaxHp = source.max_hp;
	target->MaxMp = source.max_mp;
	target->Hp = source.hp;
	target->Mp = source.mp;
	target->Str = static_cast<short>(source.str);
	target->Int = static_cast<short>(source.int_);
	target->Dex = static_cast<short>(source.dex);
	target->Con = static_cast<short>(source.con);

	for (int i = 0; i < 4; ++i)
		target->Special[i] = static_cast<short>(source.special[i]);
}

void CopyMobItem(const MobItem &source, STRUCT_ITEM *target)
{
	std::memset(target, 0, sizeof(*target));
	target->sIndex = static_cast<short>(source.index);

	for (int i = 0; i < 3; ++i)
	{
		target->stEffect[i].cEffect
			= static_cast<unsigned char>(source.effects[i].effect);
		target->stEffect[i].cValue
			= static_cast<unsigned char>(source.effects[i].value);
	}
}

void CopyItemSpec(const ItemSpec &source, STRUCT_ITEM *target)
{
	std::memset(target, 0, sizeof(*target));
	target->sIndex = static_cast<short>(source.index);

	for (int i = 0; i < 3; ++i)
	{
		target->stEffect[i].cEffect
			= static_cast<unsigned char>(source.effects[i].effect);
		target->stEffect[i].cValue
			= static_cast<unsigned char>(source.effects[i].value);
	}
}

} // namespace

void ApplyMobSpec(const MobSpec &spec, STRUCT_MOB *mob)
{
	if (mob == nullptr)
		return;

	std::memset(mob, 0, sizeof(*mob));

	const std::string &name = spec.mob_name.empty() ? spec.name : spec.mob_name;
	std::strncpy(mob->MobName, name.c_str(), NAME_LENGTH - 1);
	mob->Clan = static_cast<char>(spec.clan);
	mob->Merchant = static_cast<unsigned char>(spec.merchant);
	mob->Guild = static_cast<unsigned short>(spec.guild);
	mob->Class = static_cast<unsigned char>(spec.mob_class);
	mob->Rsv = static_cast<unsigned short>(spec.rsv);
	mob->Quest = static_cast<unsigned char>(spec.quest);
	mob->Coin = spec.coin;
	mob->Exp = spec.exp;
	mob->SPX = static_cast<short>(spec.spx);
	mob->SPY = static_cast<short>(spec.spy);
	CopyScore(spec.score, &mob->BaseScore);
	CopyScore(spec.score, &mob->CurrentScore);

	for (const MobItem &item : spec.equip)
	{
		if (item.slot < 0 || item.slot >= MAX_EQUIP)
			continue;

		CopyMobItem(item, &mob->Equip[item.slot]);
	}

	for (const MobItem &item : spec.carry)
	{
		if (item.slot < 0 || item.slot >= MAX_CARRY)
			continue;

		CopyMobItem(item, &mob->Carry[item.slot]);
	}

	mob->LearnedSkill = static_cast<std::int32_t>(spec.learned_skill);
	mob->Magic = spec.magic;
	mob->ScoreBonus = static_cast<unsigned short>(spec.score_bonus);
	mob->SpecialBonus = static_cast<unsigned short>(spec.special_bonus);
	mob->SkillBonus = static_cast<unsigned short>(spec.skill_bonus);
	mob->Critical = static_cast<unsigned char>(spec.critical);
	mob->SaveMana = static_cast<unsigned char>(spec.save_mana);

	for (int i = 0; i < 4; ++i)
		mob->SkillBar[i] = static_cast<unsigned char>(spec.skill_bar[i]);

	mob->GuildLevel = static_cast<unsigned char>(spec.guild_level);
	mob->RegenHP = static_cast<unsigned short>(spec.regen_hp);
	mob->RegenMP = static_cast<unsigned short>(spec.regen_mp);

	for (int i = 0; i < 4; ++i)
		mob->Resist[i] = static_cast<char>(spec.resist[i]);
}

void ApplyMerchantSpec(const MerchantEntry &entry, STRUCT_MERC *merc)
{
	if (merc == nullptr)
		return;

	std::memset(merc, 0, sizeof(*merc));

	merc->Active = 1;
	merc->GenerateIndex = entry.generate_index;
	std::strncpy(merc->MobName, entry.mob_name.c_str(), NAME_LENGTH - 1);
	merc->MobName[NAME_LENGTH - 1] = 0;
	merc->RenewTime = entry.renew_seconds;
	merc->RebornTime = entry.reborn_seconds;

	for (const MerchantItem &item : entry.items)
	{
		if (item.slot < 0 || item.slot >= MAX_CARRY)
			continue;

		CopyItemSpec(item.item, &merc->Carry[item.slot]);
		merc->MaxStock[item.slot] = static_cast<short>(item.stock);
		merc->Stock[item.slot] = static_cast<short>(item.stock);
	}
}

bool ApplyShared(const Snapshot &snapshot, std::string *error)
{
	if (!Check(snapshot, error))
		return false;

	ApplyEffects(snapshot);
	ApplyRates(snapshot);
	ApplyInitItems(snapshot);
	ApplyItems(snapshot);
	ApplySkills(snapshot);
	ApplyMessages(snapshot);
	ApplyMobNames(snapshot);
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
