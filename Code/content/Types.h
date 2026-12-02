/*
 * Content pack model.
 *
 * A versioned manifest and typed TOML tables replace the legacy content
 * readers. This header is deliberately free of Basedef.h: parsing and
 * validation stay testable without the legacy 32-bit ABI headers.
 */

#ifndef W2PP_CONTENT_TYPES_H
#define W2PP_CONTENT_TYPES_H

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace content
{

constexpr std::int32_t kContentVersion = 1;

// Legacy table limits the pack must preserve. They are repeated here instead of
// including Basedef.h so the model and its tests stay ABI independent.
constexpr std::int32_t kMaxEffectIndex = 128;
constexpr std::int32_t kEffectNameLength = 24;       // including the NUL
constexpr std::int32_t kMaxGuildGroups = 10;
constexpr std::int32_t kMaxGuildServers = 16;
constexpr std::int32_t kMaxGuilds = 4096;
constexpr std::int32_t kGuildNameLength = 12;        // including the NUL
constexpr std::int32_t kMaxInitItems = 256;
constexpr std::int32_t kMaxCastleQuests = 64;
constexpr std::int32_t kMaxPrizeSlots = 64;
constexpr std::int32_t kLevelClasses = 4;
constexpr std::int32_t kLevelBuilds = 4;
constexpr std::int32_t kMaxLevel = 399;              // 0..399
constexpr std::int32_t kMaxItemIndex = 6499;         // MAX_ITEMLIST - 1
constexpr std::int32_t kMaxMobIndex = 24999;         // MAX_MOB - 1
constexpr std::int32_t kMaxStaticEffects = 12;       // MAX_STATICEFFECT
constexpr std::int32_t kItemNameLength = 64;         // ITEMNAME_LENGTH
constexpr std::int32_t kItemRequirements = 5;
constexpr std::int32_t kMaxSkillIndex = 249;         // MAX_SKILLINDEX - 1
constexpr std::int32_t kSkillActions = 6;
constexpr std::int32_t kMaxMessageIndex = 2000;      // MAX_STRING
constexpr std::int32_t kMessageLength = 128;
constexpr std::int32_t kMaxMobNames = 600;           // MAX_ENGLISH
constexpr std::int32_t kMobNameLength = 16;          // NAME_LENGTH

constexpr std::int32_t kSancSlots = 12;
constexpr std::int32_t kSancGrades = 5;
constexpr std::int32_t kQuestRanks = 5;
constexpr std::int32_t kQuestExpValues = 2;
constexpr std::int32_t kQuestLevelValues = 4;
constexpr std::int32_t kEhreSlots = 10;
constexpr std::int32_t kOdinSlots = 12;
constexpr std::int32_t kItemSancSlots = 11;
constexpr std::int32_t kItemSancMinusSlots = 4;
constexpr std::int32_t kAnvilSlots = 3;
constexpr std::int32_t kCastleExpSlots = 6;
constexpr std::int32_t kItemEffects = 3;

enum class PackId
{
	Effects,
	Rates,
	Guilds,
	InitItems,
	LevelItems,
	CastleQuests,
	Items,
	Skills,
	Messages,
	MobNames,
	Unknown
};

// Which process is loading the pack. Both servers need the shared packs;
// TMSrv additionally needs the TMSrv-only packs.
enum class Process
{
	DbServer,
	GameServer
};

// Report consumer names used by the manifest.
const char *ProcessName(Process process);
bool ParseProcessName(const std::string &name, Process *process);

const char *PackIdName(PackId id);
bool ParsePackId(const char *name, PackId *id);

// Fixed pack order used by the manifest and by deterministic serialization.
constexpr PackId kPackOrder[] =
{
	PackId::Effects,
	PackId::Rates,
	PackId::Guilds,
	PackId::InitItems,
	PackId::LevelItems,
	PackId::CastleQuests,
	PackId::Items,
	PackId::Skills,
	PackId::Messages,
	PackId::MobNames
};

bool RequiredFor(PackId id, Process process);

struct Diagnostic
{
	std::string pack;
	std::string file;
	std::string record;
	std::string field;
	std::string message;
	std::string accepted;

	// One-line operator-facing text naming pack, file, record, field and range.
	std::string Text() const;
};

struct EffectEntry
{
	std::int32_t id = 0;
	std::string name;
};

struct GuildEntry
{
	std::int32_t group = 0;
	std::int32_t server = 0;
	std::int32_t guild = 0;
	std::array<std::string, 4> names{};
};

struct RatesData
{
	std::array<std::int32_t, kSancSlots> po{};
	std::array<std::int32_t, kSancSlots> pl{};
	std::array<std::int32_t, kSancGrades> po_grade{};
	std::array<std::int32_t, kSancGrades> pl_grade{};

	std::array<std::array<std::int32_t, kQuestExpValues>, kQuestRanks> exp{};
	std::array<std::int32_t, kQuestRanks> coin{};
	std::array<std::array<std::int32_t, kQuestLevelValues>, kQuestRanks> level{};

	std::array<std::int32_t, kEhreSlots> ehre{};
	std::array<std::int32_t, kOdinSlots> odin{};
	std::array<std::int32_t, kItemSancSlots> item_sanc{};
	std::array<std::int32_t, kItemSancMinusSlots> item_sanc_minus{};
	std::array<std::int32_t, kAnvilSlots> anvil_chance{};

	std::int32_t tiny_base = 0;
	std::int32_t shany_base = 0;
	std::int32_t ailyn_base = 0;
	std::int32_t agatha_base = 0;
};

struct InitItemEntry
{
	std::int32_t ordinal = 0;
	std::int32_t index = 0;
	std::int32_t x = 0;
	std::int32_t y = 0;
	std::int32_t rotate = 0;
};

struct ItemEffect
{
	std::int32_t effect = 0;
	std::int32_t value = 0;
};

struct ItemSpec
{
	std::int32_t index = 0;
	std::array<ItemEffect, kItemEffects> effects{};
};

struct LevelItemEntry
{
	std::int32_t cls = 0;
	std::int32_t build = 0;
	std::int32_t level = 0;
	ItemSpec item;
};

using LevelItemMatrix =
	std::array<std::array<std::array<ItemSpec, kMaxLevel + 1>, kLevelBuilds>,
		kLevelClasses>;

struct CastlePrize
{
	std::int32_t slot = 0;
	ItemSpec item;
};

struct CastleQuestEntry
{
	std::int32_t id = 0;
	std::int32_t mob_initial = 0;
	std::int32_t mob_end = 0;
	std::array<std::int32_t, 2> boss{};
	std::array<std::int32_t, kCastleExpSlots> exp_prize{};
	bool party_prize = false;
	std::int32_t quest_time = 0;
	std::int32_t coin_prize = 0;
	std::vector<CastlePrize> prizes;
};

struct ItemEntry
{
	std::int32_t index = 0;
	std::string name;
	std::int32_t mesh = 0;
	std::int32_t texture = 0;
	std::int32_t visual_effect = 0;
	std::array<std::int32_t, kItemRequirements> req{};
	std::array<ItemEffect, kMaxStaticEffects> effects{};
	std::int32_t price = 0;
	std::int32_t unique = 0;
	std::int32_t pos = 0;
	std::int32_t extra = 0;
	std::int32_t grade = 0;
};

struct SkillEntry
{
	std::int32_t index = 0;
	std::int32_t skill_point = 0;
	std::int32_t target_type = 0;
	std::int32_t mana = 0;
	std::int32_t delay = 0;
	std::int32_t range = 0;
	std::int32_t instance_type = 0;
	std::int32_t instance_value = 0;
	std::int32_t tick_type = 0;
	std::int32_t tick_value = 0;
	std::int32_t affect_type = 0;
	std::int32_t affect_value = 0;
	std::int32_t affect_time = 0;
	std::array<std::int32_t, kSkillActions> action{};
	std::int32_t instance_attribute = 0;
	std::int32_t tick_attribute = 0;
	std::int32_t aggressive = 0;
	std::int32_t max_target = 0;
	std::int32_t party = 0;
	std::int32_t affect_resist = 0;
	std::int32_t passive = 0;
};

struct MessageEntry
{
	std::int32_t id = 0;
	std::string text;
};

struct MobNameEntry
{
	std::int32_t id = 0;
	std::string name;
	std::string display;
};

struct ManifestEntry
{
	PackId id = PackId::Unknown;
	std::string file;
	std::int32_t records = 0;
	std::string sha256;
	std::vector<std::string> consumers;
};

struct Snapshot
{
	std::int32_t content_version = kContentVersion;
	std::string manifest_path;
	std::vector<ManifestEntry> manifest;

	bool has_effects = false;
	bool has_rates = false;
	bool has_guilds = false;
	bool has_init_items = false;
	bool has_level_items = false;
	bool has_castle_quests = false;
	bool has_items = false;
	bool has_skills = false;
	bool has_messages = false;
	bool has_mob_names = false;

	std::vector<EffectEntry> effects;
	RatesData rates;
	std::vector<GuildEntry> guilds;
	std::vector<InitItemEntry> init_items;
	std::vector<LevelItemEntry> level_items;
	std::vector<CastleQuestEntry> castle_quests;
	std::vector<ItemEntry> items;
	std::vector<SkillEntry> skills;
	std::vector<MessageEntry> messages;
	std::vector<MobNameEntry> mob_names;
};

// Salts recorded in client.toml. `present` is false when the migration could
// not recover a salt from the legacy binary and used the fixed default.
struct ClientSalts
{
	bool item_present = false;
	std::int32_t item = 0;
	bool skill_present = false;
	std::int32_t skill = 0;
};

// Replays the legacy all-class/all-build expansion rules without touching the
// legacy globals, so the expansion is testable in isolation.
LevelItemMatrix ExpandLevelItems(const std::vector<LevelItemEntry> &entries);

} // namespace content

#endif
