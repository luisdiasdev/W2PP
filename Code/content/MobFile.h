/*
 * Legacy on-disk mob record layout.
 *
 * The mob archetypes are raw STRUCT_MOB files (816 bytes on Win32 x86). The
 * content library deliberately does not include Basedef.h, so this header
 * declares the same fixed layout with explicit widths and padding. The
 * converter reads that layout and maps it to MobSpec; tests use the reverse
 * direction to build fixtures.
 */

#ifndef W2PP_CONTENT_MOBFILE_H
#define W2PP_CONTENT_MOBFILE_H

#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace content
{

constexpr std::size_t kLegacyMobSize = 816;
constexpr std::size_t kLegacyMobScoreSize = 48;
constexpr std::size_t kLegacyMobItemSize = 8;
constexpr std::size_t kLegacyOldMobSize = 756;
constexpr std::size_t kLegacyOldMobExtendedSize = 920;

struct LegacyMobItem
{
	std::int16_t index;
	std::uint8_t effect[kMobItemEffects];
	std::uint8_t value[kMobItemEffects];
};

struct LegacyMobScore
{
	std::int32_t level;
	std::int32_t ac;
	std::int32_t damage;
	std::uint8_t merchant;
	std::uint8_t attack_run;
	std::uint8_t direction;
	std::uint8_t chaos_rate;
	std::int32_t max_hp;
	std::int32_t max_mp;
	std::int32_t hp;
	std::int32_t mp;
	std::int16_t str;
	std::int16_t int_;
	std::int16_t dex;
	std::int16_t con;
	std::int16_t special[4];
};

struct alignas(8) LegacyMobRecord
{
	char mob_name[kMobNameLength];
	std::int8_t clan;
	std::uint8_t merchant;
	std::uint16_t guild;
	std::uint8_t mob_class;
	std::uint16_t rsv;
	std::uint8_t quest;
	std::uint8_t pad0[3];
	std::int32_t coin;
	std::int64_t exp;
	std::int16_t spx;
	std::int16_t spy;
	LegacyMobScore base_score;
	LegacyMobScore current_score;
	LegacyMobItem equip[kMaxEquipSlots];
	LegacyMobItem carry[kMaxCarrySlots];
	std::int32_t learned_skill;
	std::uint32_t magic;
	std::uint16_t score_bonus;
	std::uint16_t special_bonus;
	std::uint16_t skill_bonus;
	std::uint8_t critical;
	std::uint8_t save_mana;
	std::uint8_t skill_bar[4];
	std::uint8_t guild_level;
	std::uint8_t pad1;
	std::uint16_t regen_hp;
	std::uint16_t regen_mp;
	std::int8_t resist[4];
	std::uint8_t pad2[6];
};

static_assert(sizeof(LegacyMobScore) == kLegacyMobScoreSize,
	"legacy STRUCT_SCORE must stay 48 bytes");
static_assert(sizeof(LegacyMobItem) == kLegacyMobItemSize,
	"legacy STRUCT_ITEM must stay 8 bytes");
static_assert(sizeof(LegacyMobRecord) == kLegacyMobSize,
	"legacy STRUCT_MOB must stay 816 bytes");
static_assert(offsetof(LegacyMobRecord, coin) == 28,
	"legacy STRUCT_MOB::Coin must start at offset 28");
static_assert(offsetof(LegacyMobRecord, exp) == 32,
	"legacy STRUCT_MOB::Exp must start at offset 32");
static_assert(offsetof(LegacyMobRecord, equip) == 140,
	"legacy STRUCT_MOB::Equip must start at offset 140");
static_assert(offsetof(LegacyMobRecord, carry) == 268,
	"legacy STRUCT_MOB::Carry must start at offset 268");
static_assert(offsetof(LegacyMobRecord, learned_skill) == 780,
	"legacy STRUCT_MOB::LearnedSkill must start at offset 780");

// The 2023 Korean-era STRUCT_MOB_OLD layout (756 bytes). Some deployed trees
// still contain these records, plus a 920-byte variant that appends 164 bytes
// of client-only data after the same fields.
struct LegacyOldMobScore
{
	std::int16_t level;
	std::int16_t ac;
	std::int16_t damage;
	std::uint8_t reserved;
	std::uint8_t attack_run;
	std::uint16_t max_hp;
	std::uint16_t max_mp;
	std::uint16_t hp;
	std::uint16_t mp;
	std::int16_t str;
	std::int16_t int_;
	std::int16_t dex;
	std::int16_t con;
	std::uint8_t special[4];
};

struct alignas(4) LegacyOldMobRecord
{
	char mob_name[kMobNameLength];
	std::int8_t clan;
	std::uint8_t merchant;
	std::uint16_t guild;
	std::uint8_t mob_class;
	std::int8_t rsv;
	std::uint16_t quest;
	std::int32_t coin;
	std::uint32_t exp;
	std::uint16_t home_x;
	std::uint16_t home_y;
	LegacyOldMobScore base_score;
	LegacyOldMobScore current_score;
	LegacyMobItem equip[kMaxEquipSlots];
	LegacyMobItem carry[kMaxCarrySlots];
	std::uint32_t learned_skill;
	std::int16_t score_bonus;
	std::int16_t special_bonus;
	std::int16_t skill_bonus;
	std::uint8_t critical;
	std::uint8_t save_mana;
	std::uint8_t short_skill[4];
	std::uint8_t guild_level;
	std::uint8_t magic;
	std::uint8_t regen_hp;
	std::uint8_t regen_mp;
	std::uint8_t resist[4];
};

static_assert(sizeof(LegacyOldMobScore) == 28,
	"legacy STRUCT_SCORE_OLD must stay 28 bytes");
static_assert(sizeof(LegacyOldMobRecord) == kLegacyOldMobSize,
	"legacy STRUCT_MOB_OLD must stay 756 bytes");
static_assert(offsetof(LegacyOldMobRecord, coin) == 24,
	"STRUCT_MOB_OLD::Coin must start at offset 24");
static_assert(offsetof(LegacyOldMobRecord, base_score) == 36,
	"STRUCT_MOB_OLD::BaseScore must start at offset 36");
static_assert(offsetof(LegacyOldMobRecord, equip) == 92,
	"STRUCT_MOB_OLD::Equip must start at offset 92");
static_assert(offsetof(LegacyOldMobRecord, carry) == 220,
	"STRUCT_MOB_OLD::Carry must start at offset 220");
static_assert(offsetof(LegacyOldMobRecord, learned_skill) == 732,
	"STRUCT_MOB_OLD::LearnedSkill must start at offset 732");

// Maps the on-disk record to the pack model. `name` is the lookup/preset name
// and is copied to MobSpec::name; the effective score is the current score,
// matching ReadMob and LoadBaseMobSet, which overwrite the base score.
MobSpec MobSpecFromLegacyMob(const LegacyMobRecord &record,
	const std::string &name);

// Maps the 2023 Korean-era record (756 bytes, or the first 756 bytes of the
// 920-byte variant) to the current model.
MobSpec MobSpecFromOldLegacyMob(const LegacyOldMobRecord &record,
	const std::string &name);

// Builds the on-disk record from the pack model. Base and current score are
// both written from MobSpec::score.
LegacyMobRecord LegacyMobFromSpec(const MobSpec &spec);

// True when `bytes` is exactly one legacy mob record.
bool ReadLegacyMobRecord(const std::string &bytes, LegacyMobRecord *record);

// Reads any accepted legacy layout (816 current, 756 old, 920 old plus an
// appended client block) and maps it to the pack model. Unknown sizes are a
// diagnostic naming the accepted layouts.
bool ReadLegacyMobSpec(const std::string &bytes, const std::string &name,
	MobSpec *spec, std::string *error);

} // namespace content

#endif
