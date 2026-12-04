#include "Types.h"

#include <sstream>

namespace content
{
namespace
{

struct PackName
{
	PackId id;
	const char *name;
};

const PackName kPackNames[] =
{
	{ PackId::Effects, "effects" },
	{ PackId::Rates, "rates" },
	{ PackId::Guilds, "guilds" },
	{ PackId::InitItems, "init_items" },
	{ PackId::LevelItems, "level_items" },
	{ PackId::CastleQuests, "castle_quests" },
	{ PackId::Items, "items" },
	{ PackId::Skills, "skills" },
	{ PackId::Messages, "messages" },
	{ PackId::MobNames, "mob_names" },
	{ PackId::Mobs, "mobs" },
	{ PackId::Summons, "summons" },
	{ PackId::BaseMobs, "base_mobs" },
	{ PackId::Spawns, "spawns" },
	{ PackId::Merchants, "merchants" },
	{ PackId::Maps, "maps" }
};

} // namespace

const char *ProcessName(Process process)
{
	return process == Process::GameServer ? "tmsrv" : "dbsrv";
}

bool ParseProcessName(const std::string &name, Process *process)
{
	if (name == "dbsrv")
	{
		if (process != nullptr)
			*process = Process::DbServer;

		return true;
	}

	if (name == "tmsrv")
	{
		if (process != nullptr)
			*process = Process::GameServer;

		return true;
	}

	return false;
}

const char *PackIdName(PackId id)
{
	for (const PackName &entry : kPackNames)
	{
		if (entry.id == id)
			return entry.name;
	}

	return "unknown";
}

bool ParsePackId(const char *name, PackId *id)
{
	if (name == nullptr)
		return false;

	for (const PackName &entry : kPackNames)
	{
		if (std::string(entry.name) == name)
		{
			if (id != nullptr)
				*id = entry.id;

			return true;
		}
	}

	return false;
}

bool RequiredFor(PackId id, Process process)
{
	switch (id)
	{
	case PackId::Effects:
	case PackId::Guilds:
	case PackId::InitItems:
	case PackId::Items:
	case PackId::Skills:
		return true;

	case PackId::Rates:
	case PackId::LevelItems:
	case PackId::CastleQuests:
	case PackId::Messages:
	case PackId::MobNames:
		return process == Process::GameServer;

	case PackId::Mobs:
	case PackId::Summons:
	case PackId::Spawns:
	case PackId::Merchants:
	case PackId::Maps:
		return process == Process::GameServer;

	case PackId::BaseMobs:
		return process == Process::DbServer;

	case PackId::Unknown:
		break;
	}

	return false;
}

std::string Diagnostic::Text() const
{
	std::ostringstream stream;

	if (!file.empty())
		stream << file << ": ";

	if (!pack.empty())
		stream << "[" << pack << "] ";

	if (!record.empty())
	{
		stream << record;

		if (!field.empty())
			stream << "." << field;

		stream << ": ";
	}
	else if (!field.empty())
	{
		stream << field << ": ";
	}

	if (!message.empty())
		stream << message;

	if (!accepted.empty())
		stream << " (accepted: " << accepted << ")";

	return stream.str();
}

LevelItemMatrix ExpandLevelItems(const std::vector<LevelItemEntry> &entries)
{
	LevelItemMatrix matrix{};

	for (const LevelItemEntry &entry : entries)
	{
		if (entry.level < 0 || entry.level > kMaxLevel)
			continue;

		const std::int32_t first_class = entry.cls == kLevelClasses
			? 0 : entry.cls;
		const std::int32_t last_class = entry.cls == kLevelClasses
			? kLevelClasses - 1 : entry.cls;
		const std::int32_t first_build = entry.build == kLevelBuilds
			? 0 : entry.build;
		const std::int32_t last_build = entry.build == kLevelBuilds
			? kLevelBuilds - 1 : entry.build;

		for (std::int32_t cls = first_class; cls <= last_class; ++cls)
		{
			if (cls < 0 || cls >= kLevelClasses)
				continue;

			for (std::int32_t build = first_build; build <= last_build;
				++build)
			{
				if (build < 0 || build >= kLevelBuilds)
					continue;

				matrix[cls][build][entry.level] = entry.item;
			}
		}
	}

	return matrix;
}

} // namespace content
