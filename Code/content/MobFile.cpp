#include "MobFile.h"

#include <algorithm>
#include <cstring>

namespace content
{
namespace
{

std::string NameBytes(const char *bytes, std::size_t size)
{
	std::size_t length = 0;

	while (length < size && bytes[length] != '\0')
		++length;

	return std::string(bytes, length);
}

void CopyScore(const LegacyMobScore &source, MobScore *target)
{
	target->level = source.level;
	target->ac = source.ac;
	target->damage = source.damage;
	target->merchant = source.merchant;
	target->attack_run = source.attack_run;
	target->direction = source.direction;
	target->chaos_rate = source.chaos_rate;
	target->max_hp = source.max_hp;
	target->max_mp = source.max_mp;
	target->hp = source.hp;
	target->mp = source.mp;
	target->str = source.str;
	target->int_ = source.int_;
	target->dex = source.dex;
	target->con = source.con;

	for (std::size_t i = 0; i < target->special.size(); ++i)
		target->special[i] = source.special[i];
}

LegacyMobScore ScoreRecord(const MobScore &source)
{
	LegacyMobScore target{};
	target.level = source.level;
	target.ac = source.ac;
	target.damage = source.damage;
	target.merchant = static_cast<std::uint8_t>(source.merchant);
	target.attack_run = static_cast<std::uint8_t>(source.attack_run);
	target.direction = static_cast<std::uint8_t>(source.direction);
	target.chaos_rate = static_cast<std::uint8_t>(source.chaos_rate);
	target.max_hp = source.max_hp;
	target.max_mp = source.max_mp;
	target.hp = source.hp;
	target.mp = source.mp;
	target.str = static_cast<std::int16_t>(source.str);
	target.int_ = static_cast<std::int16_t>(source.int_);
	target.dex = static_cast<std::int16_t>(source.dex);
	target.con = static_cast<std::int16_t>(source.con);

	for (std::size_t i = 0; i < 4; ++i)
		target.special[i] = static_cast<std::int16_t>(source.special[i]);

	return target;
}

std::vector<MobItem> ItemsFromLegacy(const LegacyMobItem *items,
	std::size_t count)
{
	std::vector<MobItem> parsed;

	for (std::size_t slot = 0; slot < count; ++slot)
	{
		const LegacyMobItem &item = items[slot];

		bool empty = item.index == 0;

		for (std::size_t e = 0; e < kMobItemEffects && empty; ++e)
		{
			if (item.effect[e] != 0 || item.value[e] != 0)
				empty = false;
		}

		if (empty)
			continue;

		MobItem entry;
		entry.slot = static_cast<std::int32_t>(slot);
		entry.index = item.index;

		for (std::size_t e = 0; e < entry.effects.size(); ++e)
		{
			entry.effects[e].effect = item.effect[e];
			entry.effects[e].value = item.value[e];
		}

		parsed.push_back(entry);
	}

	return parsed;
}

void ItemsToLegacy(const std::vector<MobItem> &items, LegacyMobItem *target,
	std::size_t count)
{
	for (const MobItem &item : items)
	{
		if (item.slot < 0 || static_cast<std::size_t>(item.slot) >= count)
			continue;

		LegacyMobItem &entry = target[item.slot];
		entry.index = static_cast<std::int16_t>(item.index);

		for (std::size_t e = 0; e < item.effects.size(); ++e)
		{
			entry.effect[e] = static_cast<std::uint8_t>(
				item.effects[e].effect);
			entry.value[e] = static_cast<std::uint8_t>(
				item.effects[e].value);
		}
	}
}

} // namespace

bool ReadLegacyMobRecord(const std::string &bytes, LegacyMobRecord *record)
{
	if (record == nullptr || bytes.size() != kLegacyMobSize)
		return false;

	std::memcpy(record, bytes.data(), kLegacyMobSize);
	return true;
}

MobSpec MobSpecFromOldLegacyMob(const LegacyOldMobRecord &record,
	const std::string &name)
{
	MobSpec spec;
	spec.name = name;
	spec.mob_name = NameBytes(record.mob_name, sizeof(record.mob_name));
	spec.clan = record.clan;
	spec.merchant = record.merchant;
	spec.guild = record.guild;
	spec.mob_class = record.mob_class;
	spec.rsv = static_cast<std::uint8_t>(record.rsv);
	spec.quest = record.quest;
	spec.coin = record.coin;
	spec.exp = record.exp;
	spec.spx = record.home_x;
	spec.spy = record.home_y;

	const LegacyOldMobScore &score = record.current_score;
	spec.score.level = score.level;
	spec.score.ac = score.ac;
	spec.score.damage = score.damage;
	spec.score.merchant = score.reserved;
	spec.score.attack_run = score.attack_run;
	spec.score.direction = 0;
	spec.score.chaos_rate = 0;
	spec.score.max_hp = score.max_hp;
	spec.score.max_mp = score.max_mp;
	spec.score.hp = score.hp;
	spec.score.mp = score.mp;
	spec.score.str = score.str;
	spec.score.int_ = score.int_;
	spec.score.dex = score.dex;
	spec.score.con = score.con;

	for (std::size_t i = 0; i < spec.score.special.size(); ++i)
		spec.score.special[i] = score.special[i];

	spec.equip = ItemsFromLegacy(record.equip, kMaxEquipSlots);
	spec.carry = ItemsFromLegacy(record.carry, kMaxCarrySlots);
	spec.learned_skill = record.learned_skill;
	spec.score_bonus = record.score_bonus;
	spec.special_bonus = record.special_bonus;
	spec.skill_bonus = record.skill_bonus;
	spec.critical = record.critical;
	spec.save_mana = record.save_mana;

	for (std::size_t i = 0; i < spec.skill_bar.size(); ++i)
		spec.skill_bar[i] = record.short_skill[i];

	spec.guild_level = record.guild_level;
	spec.magic = record.magic;
	spec.regen_hp = record.regen_hp;
	spec.regen_mp = record.regen_mp;

	for (std::size_t i = 0; i < spec.resist.size(); ++i)
		spec.resist[i] = static_cast<std::int8_t>(record.resist[i]);

	return spec;
}

bool ReadLegacyMobSpec(const std::string &bytes, const std::string &name,
	MobSpec *spec, std::string *error)
{
	if (spec == nullptr)
		return false;

	if (bytes.size() == kLegacyMobSize)
	{
		LegacyMobRecord record;
		ReadLegacyMobRecord(bytes, &record);
		*spec = MobSpecFromLegacyMob(record, name);
		return true;
	}

	if (bytes.size() == kLegacyOldMobSize
		|| bytes.size() == kLegacyOldMobExtendedSize)
	{
		LegacyOldMobRecord record;
		std::memcpy(&record, bytes.data(), kLegacyOldMobSize);
		*spec = MobSpecFromOldLegacyMob(record, name);
		return true;
	}

	if (error != nullptr)
	{
		*error = "record size is " + std::to_string(bytes.size())
			+ " bytes; expected " + std::to_string(kLegacyMobSize) + ", "
			+ std::to_string(kLegacyOldMobSize) + " or "
			+ std::to_string(kLegacyOldMobExtendedSize);
	}

	return false;
}

MobSpec MobSpecFromLegacyMob(const LegacyMobRecord &record,
	const std::string &name)
{
	MobSpec spec;
	spec.name = name;
	spec.mob_name = NameBytes(record.mob_name, sizeof(record.mob_name));
	spec.clan = record.clan;
	spec.merchant = record.merchant;
	spec.guild = record.guild;
	spec.mob_class = record.mob_class;
	spec.rsv = record.rsv;
	spec.quest = record.quest;
	spec.coin = record.coin;
	spec.exp = record.exp;
	spec.spx = record.spx;
	spec.spy = record.spy;
	CopyScore(record.current_score, &spec.score);
	spec.equip = ItemsFromLegacy(record.equip, kMaxEquipSlots);
	spec.carry = ItemsFromLegacy(record.carry, kMaxCarrySlots);
	spec.learned_skill = static_cast<std::uint32_t>(record.learned_skill);
	spec.magic = record.magic;
	spec.score_bonus = record.score_bonus;
	spec.special_bonus = record.special_bonus;
	spec.skill_bonus = record.skill_bonus;
	spec.critical = record.critical;
	spec.save_mana = record.save_mana;

	for (std::size_t i = 0; i < spec.skill_bar.size(); ++i)
		spec.skill_bar[i] = record.skill_bar[i];

	spec.guild_level = record.guild_level;
	spec.regen_hp = record.regen_hp;
	spec.regen_mp = record.regen_mp;

	for (std::size_t i = 0; i < spec.resist.size(); ++i)
		spec.resist[i] = record.resist[i];

	return spec;
}

LegacyMobRecord LegacyMobFromSpec(const MobSpec &spec)
{
	LegacyMobRecord record{};

	const std::string &name = spec.mob_name.empty() ? spec.name : spec.mob_name;
	std::strncpy(record.mob_name, name.c_str(), sizeof(record.mob_name) - 1);
	record.clan = static_cast<std::int8_t>(spec.clan);
	record.merchant = static_cast<std::uint8_t>(spec.merchant);
	record.guild = static_cast<std::uint16_t>(spec.guild);
	record.mob_class = static_cast<std::uint8_t>(spec.mob_class);
	record.rsv = static_cast<std::uint16_t>(spec.rsv);
	record.quest = static_cast<std::uint8_t>(spec.quest);
	record.coin = spec.coin;
	record.exp = spec.exp;
	record.spx = static_cast<std::int16_t>(spec.spx);
	record.spy = static_cast<std::int16_t>(spec.spy);
	record.base_score = ScoreRecord(spec.score);
	record.current_score = ScoreRecord(spec.score);
	ItemsToLegacy(spec.equip, record.equip, kMaxEquipSlots);
	ItemsToLegacy(spec.carry, record.carry, kMaxCarrySlots);
	record.learned_skill = static_cast<std::int32_t>(spec.learned_skill);
	record.magic = spec.magic;
	record.score_bonus = static_cast<std::uint16_t>(spec.score_bonus);
	record.special_bonus = static_cast<std::uint16_t>(spec.special_bonus);
	record.skill_bonus = static_cast<std::uint16_t>(spec.skill_bonus);
	record.critical = static_cast<std::uint8_t>(spec.critical);
	record.save_mana = static_cast<std::uint8_t>(spec.save_mana);

	for (std::size_t i = 0; i < spec.skill_bar.size(); ++i)
		record.skill_bar[i] = static_cast<std::uint8_t>(spec.skill_bar[i]);

	record.guild_level = static_cast<std::uint8_t>(spec.guild_level);
	record.regen_hp = static_cast<std::uint16_t>(spec.regen_hp);
	record.regen_mp = static_cast<std::uint16_t>(spec.regen_mp);

	for (std::size_t i = 0; i < spec.resist.size(); ++i)
		record.resist[i] = static_cast<std::int8_t>(spec.resist[i]);

	return record;
}

} // namespace content
