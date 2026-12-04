/*
 * TMSrv-only content tables: mob archetypes, summon slots, spawn generators,
 * level items and castle quests.
 */

#include "ContentApply.h"

#include "Basedef.h"
#include "CCastleZakum.h"
#include "CReadFiles.h"
#include "Server.h"

#include "content/ContentRuntime.h"
#include "content/LegacyApply.h"
#include "content/MapData.h"
#include "content/Packs.h"

#include <cstring>
#include <vector>

static_assert(sizeof(pHeightGrid)
		== static_cast<std::size_t>(content::kHeightmapBytes),
	"pHeightGrid must match the map pack heightmap size");
static_assert(sizeof(g_pAttribute)
		== static_cast<std::size_t>(content::kAttributeMapBytes),
	"g_pAttribute must match the map pack attribute size");

namespace
{

bool ApplyMaps(const content::Snapshot &snapshot, std::string *error)
{
	if (!snapshot.has_maps)
	{
		if (error != nullptr)
			*error = "content snapshot has no maps pack";

		return false;
	}

	return content::ApplyMapData(snapshot.maps, &pHeightGrid[0][0],
		sizeof(pHeightGrid), &g_pAttribute[0][0], sizeof(g_pAttribute), error);
}

void CopyItem(const content::ItemSpec &source, STRUCT_ITEM *target)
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

// Applies a mob record and then restores the preset name, matching ReadMob's
// behaviour: the archetype name is the lookup key, translated through the
// English table.
void ApplyPresetMob(const content::MobSpec &spec, const char *preset,
	STRUCT_MOB *target)
{
	char name[NAME_LENGTH];
	std::strncpy(name, preset, NAME_LENGTH - 1);
	name[NAME_LENGTH - 1] = 0;

	content::ApplyMobSpec(spec, target);

	std::strncpy(target->MobName, name, NAME_LENGTH - 1);
	target->MobName[NAME_LENGTH - 1] = 0;

	BASE_GetEnglish(target->MobName);

	target->BaseScore = target->CurrentScore;
}

bool ApplyMobs(const content::Snapshot &snapshot, std::string *error)
{
	if (!snapshot.has_mobs)
	{
		if (error != nullptr)
			*error = "content snapshot has no mobs pack";

		return false;
	}

	return true;
}

bool ApplySummons(const content::Snapshot &snapshot, std::string *error)
{
	if (!snapshot.has_summons)
	{
		if (error != nullptr)
			*error = "content snapshot has no summons pack";

		return false;
	}

	std::memset(mSummon.Mob, 0, sizeof(mSummon.Mob));

	for (const content::SummonEntry &entry : snapshot.summons)
	{
		if (entry.slot < 0 || entry.slot >= MAX_SUMMONLIST)
			continue;

		ApplyPresetMob(entry.mob, entry.mob.name.c_str(),
			&mSummon.Mob[entry.slot]);
	}

	return true;
}

bool ApplySpawns(const content::Snapshot &snapshot, std::string *error)
{
	if (!snapshot.has_spawns)
	{
		if (error != nullptr)
			*error = "content snapshot has no spawns pack";

		return false;
	}

	// Resolve every reference before touching the live table so a bad reload
	// leaves the previous generators in place.
	for (const content::SpawnEntry &spawn : snapshot.spawns)
	{
		if (!spawn.leader.empty()
			&& content::FindMob(snapshot, "npc", spawn.leader) == nullptr)
		{
			if (error != nullptr)
				*error = "spawn " + std::to_string(spawn.index)
					+ " names missing npc mob \"" + spawn.leader + "\"";

			return false;
		}

		if (!spawn.follower.empty()
			&& content::FindMob(snapshot, "npc", spawn.follower) == nullptr)
		{
			if (error != nullptr)
				*error = "spawn " + std::to_string(spawn.index)
					+ " names missing npc mob \"" + spawn.follower + "\"";

			return false;
		}
	}

	std::memset(mNPCGen.pList, 0, sizeof(mNPCGen.pList));
	std::memset(mNPCGen.NumOld, 0, sizeof(mNPCGen.NumOld));
	mNPCGen.NumList = 0;

	int maxIndex = -1;

	for (const content::SpawnEntry &spawn : snapshot.spawns)
	{
		if (spawn.index < 0 || spawn.index >= MAX_NPCGENERATOR)
			continue;

		NPCGENLIST &generator = mNPCGen.pList[spawn.index];
		generator.MinuteGenerate = spawn.minute_generate;
		generator.MaxNumMob = spawn.max_mobs;
		generator.MinGroup = spawn.min_group;
		generator.MaxGroup = spawn.max_group;
		generator.RouteType = spawn.route_type;
		generator.Formation = spawn.formation;
		generator.CurrentNumMob = 0;
		generator.Offset = 0;

		for (std::size_t segment = 0;
			segment < static_cast<std::size_t>(MAX_SEGMENT); ++segment)
		{
			if (segment >= spawn.segments.size())
				continue;

			const content::SpawnSegment &source = spawn.segments[segment];
			generator.SegmentListX[segment] = source.x;
			generator.SegmentListY[segment] = source.y;
			generator.SegmentRange[segment] = source.range;
			generator.SegmentWait[segment] = source.wait;
			std::strncpy(generator.SegmentAction[segment],
				source.action.c_str(),
				sizeof(generator.SegmentAction[segment]) - 1);
		}

		for (std::size_t action = 0;
			action < static_cast<std::size_t>(content::kSpawnActions);
			++action)
		{
			std::strncpy(generator.FightAction[action],
				spawn.fight_action[action].c_str(),
				sizeof(generator.FightAction[action]) - 1);
			std::strncpy(generator.FleeAction[action],
				spawn.flee_action[action].c_str(),
				sizeof(generator.FleeAction[action]) - 1);
			std::strncpy(generator.DieAction[action],
				spawn.die_action[action].c_str(),
				sizeof(generator.DieAction[action]) - 1);
		}

		if (!spawn.leader.empty())
		{
			const content::MobEntry *entry
				= content::FindMob(snapshot, "npc", spawn.leader);
			ApplyPresetMob(entry->mob, spawn.leader.c_str(),
				&generator.Leader);
			generator.Mode = MOB_USE;
		}

		if (!spawn.follower.empty())
		{
			const content::MobEntry *entry
				= content::FindMob(snapshot, "npc", spawn.follower);
			ApplyPresetMob(entry->mob, spawn.follower.c_str(),
				&generator.Follower);
			generator.Mode = MOB_USE;
		}

		if (spawn.index > maxIndex)
			maxIndex = spawn.index;
	}

	mNPCGen.NumList = maxIndex + 1;
	return true;
}

bool ApplyMerchants(const content::Snapshot &snapshot, std::string *error)
{
	if (!snapshot.has_merchants)
	{
		if (error != nullptr)
			*error = "content snapshot has no merchants pack";

		return false;
	}

	// Build the table off to the side so a failed validation or reload leaves
	// the live merchant table untouched.
	std::vector<STRUCT_MERC> table(MAX_MOB_MERC);

	for (const content::MerchantEntry &merchant : snapshot.merchants)
	{
		if (merchant.slot < 0 || merchant.slot >= MAX_MOB_MERC)
			continue;

		if (content::FindSpawn(snapshot, merchant.generate_index) == nullptr)
		{
			if (error != nullptr)
			{
				*error = "merchant[" + std::to_string(merchant.slot)
					+ "] names spawn generator "
					+ std::to_string(merchant.generate_index)
					+ ", which is absent from the spawns pack";
			}

			return false;
		}

		content::ApplyMerchantSpec(merchant, &table[merchant.slot]);
	}

	std::memcpy(pMobMerc, table.data(), sizeof(pMobMerc));
	return true;
}

} // namespace

bool ApplyTmsrvContent(const content::Snapshot &snapshot, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!snapshot.has_level_items || !snapshot.has_castle_quests
		|| !snapshot.has_rates || !snapshot.has_merchants
		|| !snapshot.has_maps)
	{
		if (error != nullptr)
			*error = "TMSrv content snapshot is missing a required pack";

		return false;
	}

	if (!ApplyMaps(snapshot, error) || !ApplyMobs(snapshot, error)
		|| !ApplySummons(snapshot, error) || !ApplySpawns(snapshot, error)
		|| !ApplyMerchants(snapshot, error))
		return false;

	for (int rank = 0; rank < 5; ++rank)
	{
		CReadFiles::QuestExp[rank][0] = snapshot.rates.exp[rank][0];
		CReadFiles::QuestExp[rank][1] = snapshot.rates.exp[rank][1];
		CReadFiles::QuestCoin[rank] = snapshot.rates.coin[rank];

		for (int slot = 0; slot < 4; ++slot)
			CReadFiles::QuestLevel[rank][slot]
				= snapshot.rates.level[rank][slot];
	}

	std::memset(LevelItem, 0, sizeof(LevelItem));

	const content::LevelItemMatrix matrix
		= content::ExpandLevelItems(snapshot.level_items);

	for (int cls = 0; cls < 4; ++cls)
	{
		for (int build = 0; build < 4; ++build)
		{
			for (int level = 0; level <= content::kMaxLevel; ++level)
				CopyItem(matrix[cls][build][level], &LevelItem[cls][build][level]);
		}
	}

	std::memset(CastleQuest, 0, sizeof(CastleQuest));

	for (const content::CastleQuestEntry &source : snapshot.castle_quests)
	{
		if (source.id < 0 || source.id >= MAX_CASTLE_QUEST)
			continue;

		STRUCT_CASTLEQUEST &target = CastleQuest[source.id];
		target.MOB_INITIAL = source.mob_initial;
		target.MOB_END = source.mob_end;
		target.BOSS[0] = source.boss[0];
		target.BOSS[1] = source.boss[1];
		target.CoinPrize = source.coin_prize;
		target.PartyPrize = source.party_prize ? 1 : 0;
		target.QuestTime = source.quest_time;

		for (int i = 0; i < content::kCastleExpSlots; ++i)
			target.ExpPrize[i] = source.exp_prize[i];

		for (const content::CastlePrize &prize : source.prizes)
		{
			if (prize.slot < 0 || prize.slot >= MAX_CARRY)
				continue;

			CopyItem(prize.item, &target.Prize[prize.slot]);
		}
	}

	return true;
}

bool ReloadTmsrvSpawns(std::string *error)
{
	if (!content::ReloadSpawns(error))
		return false;

	return ApplySpawns(content::Current(), error);
}

bool ReloadTmsrvMerchants(std::string *error)
{
	if (!content::ReloadMerchants(error))
		return false;

	return ApplyMerchants(content::Current(), error);
}
