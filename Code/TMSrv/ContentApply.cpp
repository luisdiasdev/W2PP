#include "ContentApply.h"

#include "Basedef.h"
#include "CCastleZakum.h"
#include "CReadFiles.h"
#include "Server.h"

#include <cstring>

namespace
{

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

} // namespace

bool ApplyTmsrvContent(const content::Snapshot &snapshot, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!snapshot.has_level_items || !snapshot.has_castle_quests
		|| !snapshot.has_rates)
	{
		if (error != nullptr)
			*error = "TMSrv content snapshot is missing a required pack";

		return false;
	}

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
