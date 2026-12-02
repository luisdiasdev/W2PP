#include "GuildState.h"

#include "CFileDB.h"
#include "CUser.h"
#include "Server.h"

#include "../net/Connection.h"
#include "../storage/GuildRepository.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace guildstate
{
namespace
{

struct ServerState
{
	bool loaded = false;
	storage::GuildStateRecord state;
	storage::GuildZoneRecord zones[MAX_GUILDZONE];
};

int g_group = -1;
storage::GuildRepository *g_repository = nullptr;
ServerState g_servers[MAX_SERVER];

std::map<std::pair<int, int>, std::vector<unsigned char> > g_names;
std::map<int, storage::GuildInfoRecord> g_pendingInfo;
std::map<std::pair<int, int>, storage::GuildRelationRecord> g_pendingRelations;
std::map<std::pair<int, int>, storage::GuildNameRecord> g_pendingNames;
std::map<int, storage::GuildTransferRecord> g_pendingTransfers;

void Send(int server, const void *message, int size)
{
	if (server < 0 || server >= MAX_SERVER)
		return;

	if (!pUser[server].cSock.IsOpen())
		return;

	pUser[server].cSock.SendOneMessage((char *)message, size);
}

void RebuildChargedGuilds()
{
	std::memset(ChargedGuildList, 0, sizeof(ChargedGuildList));

	for (int server = 0; server < MAX_SERVER; ++server)
	{
		if (!g_servers[server].loaded)
			continue;

		for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
			ChargedGuildList[server][zone] = g_servers[server].zones[zone].charge_guild;
	}
}

void CacheState(int server, const storage::GuildStateRecord &state,
	const storage::GuildZoneRecord zones[MAX_GUILDZONE])
{
	ServerState &cached = g_servers[server];
	cached.loaded = true;
	cached.state = state;

	for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
	{
		cached.zones[zone] = zones[zone];
		cached.zones[zone].group_id = g_group;
		cached.zones[zone].server_id = server;
		cached.zones[zone].zone_id = zone;
	}

	RebuildChargedGuilds();
}

bool EnsureServer(int server, std::string *error)
{
	if (server < 0 || server >= MAX_SERVER)
	{
		if (error != nullptr)
			*error = "server index out of range";
		return false;
	}

	if (g_repository == nullptr)
	{
		if (error != nullptr)
			*error = "guild repository is not initialized";
		return false;
	}

	if (g_servers[server].loaded)
		return true;

	storage::GuildStateRecord state;
	storage::GuildZoneRecord zones[MAX_GUILDZONE];

	if (!g_repository->EnsureServer(g_group, server, &state, zones, error))
		return false;

	CacheState(server, state, zones);
	return true;
}

bool ReadName(int server, int guild, char *name)
{
	if (name == nullptr)
		return false;

	name[0] = '\0';

	auto found = g_names.find(std::make_pair(server, guild));

	if (found == g_names.end() || found->second.empty())
		return false;

	const std::size_t length = std::min<std::size_t>(
		found->second.size(), GUILDNAME_LENGTH - 1);
	std::memcpy(name, found->second.data(), length);
	name[length] = '\0';
	return true;
}

std::string NameFor(int server, int guild)
{
	char name[GUILDNAME_LENGTH];

	if (ReadName(server, guild, name))
		return name;

	char pack[128];
	std::memset(pack, 0, sizeof(pack));
	BASE_GetGuildName(g_group, guild, pack);
	return pack;
}

bool SendFailureSnapshot(int server, const char *reason)
{
	char temp[256];
	std::snprintf(temp, sizeof(temp), "err,guild snapshot for group %d server %d: %s",
		g_group, server, reason != nullptr ? reason : "unknown");
	Log(temp, "-system", 0);

	MSG_GuildStateReady ready;
	std::memset(&ready, 0, sizeof(ready));
	ready.Type = _MSG_GuildStateReady;
	ready.Size = sizeof(ready);
	ready.ID = 0;
	ready.Group = g_group;
	ready.Server = server;
	ready.Revision = 0;
	ready.Result = 1;

	Send(server, &ready, sizeof(ready));
	return false;
}

} // namespace

bool Initialize(storage::GuildRepository *repository, int group,
	std::string *error)
{
	g_repository = repository;
	g_group = group;

	for (int server = 0; server < MAX_SERVER; ++server)
		g_servers[server] = ServerState();

	g_names.clear();
	g_pendingInfo.clear();
	g_pendingRelations.clear();
	g_pendingNames.clear();
	g_pendingTransfers.clear();

	std::memset(GuildInfo, 0, sizeof(GuildInfo));
	std::memset(g_pGuildWar, 0, sizeof(g_pGuildWar));
	std::memset(g_pGuildAlly, 0, sizeof(g_pGuildAlly));
	std::memset(TransGuildConn, 0, sizeof(TransGuildConn));
	std::memset(TransGuildIndex, 0, sizeof(TransGuildIndex));
	CurrentTransInfo = 0;

	if (repository == nullptr)
	{
		if (error != nullptr)
			*error = "guild repository is not initialized";
		return false;
	}

	storage::GuildGroupState rows;

	if (!repository->LoadGroup(group, &rows, error))
	{
		if (error != nullptr)
			*error = "guild state group " + std::to_string(group) + ": " + *error;
		return false;
	}

	for (const storage::GuildStateRecord &state : rows.states)
	{
		if (state.server_id < 0 || state.server_id >= MAX_SERVER)
			continue;

		ServerState &cached = g_servers[state.server_id];
		cached.loaded = true;
		cached.state = state;

		for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
		{
			cached.zones[zone] = storage::GuildZoneRecord();
			cached.zones[zone].group_id = group;
			cached.zones[zone].server_id = state.server_id;
			cached.zones[zone].zone_id = zone;
			cached.zones[zone].city_tax = 10;
		}
	}

	for (const storage::GuildZoneRecord &zone : rows.zones)
	{
		if (zone.server_id < 0 || zone.server_id >= MAX_SERVER
			|| zone.zone_id < 0 || zone.zone_id >= MAX_GUILDZONE)
			continue;

		g_servers[zone.server_id].zones[zone.zone_id] = zone;
	}

	for (const storage::GuildInfoRecord &info : rows.info)
	{
		if (info.guild_id < 0 || info.guild_id >= 65536)
			continue;

		GuildInfo[info.guild_id].Fame = static_cast<short>(info.fame);
		GuildInfo[info.guild_id].Clan = static_cast<char>(info.clan);
		GuildInfo[info.guild_id].Citizen = static_cast<char>(info.citizen);
	}

	for (const storage::GuildRelationRecord &relation : rows.relations)
	{
		if (relation.guild_id <= 0 || relation.guild_id >= 65536)
			continue;

		if (relation.kind == storage::GuildRelationWar)
			g_pGuildWar[relation.guild_id] = static_cast<unsigned short>(
				relation.target_guild);
		else if (relation.kind == storage::GuildRelationAlly)
			g_pGuildAlly[relation.guild_id] = static_cast<unsigned short>(
				relation.target_guild);
	}

	for (const storage::GuildNameRecord &name : rows.names)
	{
		if (name.server_id < 0 || name.server_id >= MAX_SERVER)
			continue;
		if (name.guild_id < 0 || name.guild_id >= 65536)
			continue;
		if (name.guild_id / MAX_GUILD != name.server_id)
			continue;

		g_names[std::make_pair(name.server_id, name.guild_id)] = name.name;

		const int local = name.guild_id & (MAX_GUILD - 1);
		char *target = g_pGuildName[group][name.server_id][local];
		std::memset(target, 0, GUILDNAME_LENGTH);
		std::memcpy(target, name.name.data(),
			std::min<std::size_t>(name.name.size(), GUILDNAME_LENGTH - 1));
	}

	for (const storage::GuildTransferRecord &transfer : rows.transfers)
	{
		if (transfer.sequence < 0 || transfer.sequence >= MAX_TRANS)
			continue;

		TransGuildConn[transfer.sequence] = transfer.source_conn;
		TransGuildIndex[transfer.sequence] = transfer.source_guild;
		CurrentTransInfo = std::max(CurrentTransInfo, transfer.sequence + 1);
	}

	RebuildChargedGuilds();
	return true;
}

void Shutdown()
{
	FlushPending();
	g_repository = nullptr;
}

bool SendSnapshot(int server)
{
	std::string error;

	if (!EnsureServer(server, &error))
		return SendFailureSnapshot(server, error.c_str());

	RebuildChargedGuilds();

	const ServerState &cached = g_servers[server];

	MSG_GuildStateSnapshot snapshot;
	std::memset(&snapshot, 0, sizeof(snapshot));
	snapshot.Type = _MSG_GuildStateSnapshot;
	snapshot.Size = sizeof(snapshot);
	snapshot.ID = 0;
	snapshot.Group = g_group;
	snapshot.Server = server;
	snapshot.Revision = cached.state.revision;
	snapshot.GuildCounter = cached.state.guild_counter;

	for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
	{
		snapshot.ChargeGuild[zone] = cached.zones[zone].charge_guild;
		snapshot.ChallengeGuild[zone] = cached.zones[zone].challenge_guild;
		snapshot.CityTax[zone] = cached.zones[zone].city_tax;
		snapshot.Clan[zone] = cached.zones[zone].clan;
		snapshot.Victory[zone] = cached.zones[zone].victory;
		snapshot.ChallengeMoney[zone] = cached.zones[zone].challenge_money;
	}

	std::memcpy(snapshot.ChargedGuildList, ChargedGuildList,
		sizeof(snapshot.ChargedGuildList));

	Send(server, &snapshot, sizeof(snapshot));

	for (int guild = 1; guild < 65536; ++guild)
	{
		if (GuildInfo[guild].Fame == 0 && GuildInfo[guild].Clan == 0
			&& GuildInfo[guild].Citizen == 0)
			continue;

		MSG_GuildInfo info;
		std::memset(&info, 0, sizeof(info));
		info.Type = _MSG_GuildInfo;
		info.Size = sizeof(info);
		info.ID = 0;
		info.Guild = guild;
		info.GuildInfo = GuildInfo[guild];
		Send(server, &info, sizeof(info));
	}

	for (int guild = 1; guild < 65536; ++guild)
	{
		if (g_pGuildWar[guild] != 0)
		{
			MSG_STANDARDPARM2 war;
			std::memset(&war, 0, sizeof(war));
			war.Type = _MSG_War;
			war.Size = sizeof(war);
			war.ID = 0;
			war.Parm1 = guild;
			war.Parm2 = g_pGuildWar[guild];
			Send(server, &war, sizeof(war));
		}

		if (g_pGuildAlly[guild] != 0)
		{
			MSG_STANDARDPARM2 ally;
			std::memset(&ally, 0, sizeof(ally));
			ally.Type = _MSG_GuildAlly;
			ally.Size = sizeof(ally);
			ally.ID = 0;
			ally.Parm1 = guild;
			ally.Parm2 = g_pGuildAlly[guild];
			Send(server, &ally, sizeof(ally));
		}
	}

	for (const auto &entry : g_names)
	{
		if (entry.first.first != server || entry.second.empty())
			continue;

		MSG_GuildName name;
		std::memset(&name, 0, sizeof(name));
		name.Type = _MSG_GuildName;
		name.Size = sizeof(name);
		name.ID = 0;
		name.Group = g_group;
		name.Server = server;
		name.Guild = entry.first.second;
		std::memcpy(name.Name, entry.second.data(),
			std::min<std::size_t>(entry.second.size(), GUILDNAME_LENGTH - 1));

		Send(server, &name, sizeof(name));
	}

	MSG_GuildStateReady ready;
	std::memset(&ready, 0, sizeof(ready));
	ready.Type = _MSG_GuildStateReady;
	ready.Size = sizeof(ready);
	ready.ID = 0;
	ready.Group = g_group;
	ready.Server = server;
	ready.Revision = cached.state.revision;
	ready.Result = 0;

	Send(server, &ready, sizeof(ready));

	char temp[256];
	std::snprintf(temp, sizeof(temp),
		"sys,guild snapshot sent group %d server %d revision %lld counter %d",
		g_group, server, cached.state.revision, cached.state.guild_counter);
	Log(temp, "-system", 0);

	return true;
}

void ApplyUpdate(const MSG_GuildStateUpdate &message, int server)
{
	MSG_GuildStateAck ack;
	std::memset(&ack, 0, sizeof(ack));
	ack.Type = _MSG_GuildStateAck;
	ack.Size = sizeof(ack);
	ack.ID = 0;
	ack.Group = g_group;
	ack.Server = server;
	ack.Revision = message.Revision;

	if (g_repository == nullptr || message.Group != g_group
		|| message.Server != server)
	{
		ack.Result = 1;

		if (g_repository == nullptr)
			Log("err,guild state update before repository init", "-system", 0);
		else
		{
			char temp[256];
			std::snprintf(temp, sizeof(temp),
				"err,guild state update scope group %d server %d for %d/%d",
				message.Group, message.Server, g_group, server);
			Log(temp, "-system", 0);
		}

		Send(server, &ack, sizeof(ack));
		return;
	}

	storage::GuildStateRecord state;
	state.group_id = g_group;
	state.server_id = server;
	state.guild_counter = message.GuildCounter;
	state.revision = message.Revision;

	storage::GuildZoneRecord zones[MAX_GUILDZONE];

	for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
	{
		zones[zone] = storage::GuildZoneRecord();
		zones[zone].group_id = g_group;
		zones[zone].server_id = server;
		zones[zone].zone_id = zone;
		zones[zone].charge_guild = message.ChargeGuild[zone];
		zones[zone].challenge_guild = message.ChallengeGuild[zone];
		zones[zone].city_tax = message.CityTax[zone];
		zones[zone].clan = message.Clan[zone];
		zones[zone].victory = message.Victory[zone];
		zones[zone].challenge_money = message.ChallengeMoney[zone];
	}

	long long storedRevision = 0;
	std::string error;

	storage::GuildStateSaveResult result = g_repository->SaveState(
		state, zones, &storedRevision, &error);

	if (result == storage::GuildStateSaveResult::Saved)
	{
		CacheState(server, state, zones);
		ack.Result = 0;
		ack.Revision = state.revision;
		ack.StoredRevision = storedRevision;
	}
	else if (result == storage::GuildStateSaveResult::Stale)
	{
		ack.Result = 2;
		ack.Revision = message.Revision;
		ack.StoredRevision = storedRevision;

		char temp[256];
		std::snprintf(temp, sizeof(temp),
			"err,guild state stale revision %lld stored %lld group %d server %d",
			message.Revision, storedRevision, g_group, server);
		Log(temp, "-system", 0);
	}
	else
	{
		ack.Result = 1;
		ack.Revision = message.Revision;
		Log(error, "-system", 0);
	}

	Send(server, &ack, sizeof(ack));
}

void SaveInfo(int guild, const STRUCT_GUILDINFO &info)
{
	if (guild <= 0 || guild >= 65536)
		return;

	GuildInfo[guild] = info;

	if (g_repository == nullptr)
		return;

	storage::GuildInfoRecord record;
	record.group_id = g_group;
	record.guild_id = guild;
	record.fame = info.Fame;
	record.clan = static_cast<unsigned char>(info.Clan);
	record.citizen = static_cast<unsigned char>(info.Citizen);

	g_pendingInfo[guild] = record;
	FlushPending();
}

void SaveRelation(int guild, int kind, int target)
{
	if (guild <= 0 || guild >= 65536)
		return;

	if (kind == storage::GuildRelationWar)
		g_pGuildWar[guild] = static_cast<unsigned short>(target);
	else
		g_pGuildAlly[guild] = static_cast<unsigned short>(target);

	if (g_repository == nullptr)
		return;

	storage::GuildRelationRecord record;
	record.group_id = g_group;
	record.guild_id = guild;
	record.kind = kind;
	record.target_guild = target;

	g_pendingRelations[std::make_pair(guild, kind)] = record;
	FlushPending();
}

void SaveName(const MSG_GuildName &message)
{
	if (g_repository == nullptr || message.Group != g_group)
		return;

	if (message.Server < 0 || message.Server >= MAX_SERVER)
		return;

	if (message.Guild < 0 || message.Guild >= 65536
		|| message.Guild / MAX_GUILD != message.Server)
		return;

	std::vector<unsigned char> name;
	name.assign(message.Name, message.Name + strnlen(message.Name,
		GUILDNAME_LENGTH));

	g_names[std::make_pair(message.Server, message.Guild)] = name;

	const int local = message.Guild & (MAX_GUILD - 1);
	char *target = g_pGuildName[g_group][message.Server][local];
	std::memset(target, 0, GUILDNAME_LENGTH);
	std::memcpy(target, name.data(),
		std::min<std::size_t>(name.size(), GUILDNAME_LENGTH - 1));

	storage::GuildNameRecord record;
	record.group_id = g_group;
	record.server_id = message.Server;
	record.guild_id = message.Guild;
	record.name = name;

	g_pendingNames[std::make_pair(message.Server, message.Guild)] = record;
	FlushPending();
}

void FlushPending()
{
	if (g_repository == nullptr)
		return;

	std::string error;

	for (auto it = g_pendingInfo.begin(); it != g_pendingInfo.end();)
	{
		if (g_repository->SaveInfo(it->second, &error))
			it = g_pendingInfo.erase(it);
		else
		{
			Log(error, "-system", 0);
			++it;
		}
	}

	for (auto it = g_pendingRelations.begin(); it != g_pendingRelations.end();)
	{
		if (g_repository->SaveRelation(it->second, &error))
			it = g_pendingRelations.erase(it);
		else
		{
			Log(error, "-system", 0);
			++it;
		}
	}

	for (auto it = g_pendingNames.begin(); it != g_pendingNames.end();)
	{
		if (g_repository->SaveName(it->second, &error))
			it = g_pendingNames.erase(it);
		else
		{
			Log(error, "-system", 0);
			++it;
		}
	}

	for (auto it = g_pendingTransfers.begin(); it != g_pendingTransfers.end();)
	{
		if (g_repository->SaveTransfer(it->second, &error))
			it = g_pendingTransfers.erase(it);
		else
		{
			Log(error, "-system", 0);
			++it;
		}
	}
}

bool ExportGuildChamp(const std::string &path, int server, std::string *error)
{
	if (server < 0 || server >= MAX_SERVER)
	{
		if (error != nullptr)
			*error = "guild champ export: server index out of range";
		return false;
	}

	FILE *file = std::fopen(path.c_str(), "wt");

	if (file == nullptr)
	{
		if (error != nullptr)
			*error = "guild champ export: cannot open " + path;
		return false;
	}

	static const char *const city[5] = {
		"Armia", "Arzan", "Erion", "Noatun", "Nipplehein"
	};

	for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
	{
		const int guild = g_servers[server].loaded
			? g_servers[server].zones[zone].charge_guild : 0;

		const std::string name = NameFor(server, guild);

		std::fprintf(file, "%s %s b01%06d.bmp\n", city[zone],
			name.c_str(), guild);
	}

	if (std::fclose(file) != 0)
	{
		if (error != nullptr)
			*error = "guild champ export: cannot write " + path;
		return false;
	}

	return true;
}

// Keeps the transfer map write-through: called by ConvertGuildNumber when a
// guild-number remap is allocated.
void SaveTransfer(int server, int sequence, int guild)
{
	if (g_repository == nullptr)
		return;

	storage::GuildTransferRecord record;
	record.group_id = g_group;
	record.sequence = sequence;
	record.source_conn = server;
	record.source_guild = guild;

	g_pendingTransfers[sequence] = record;
	FlushPending();
}

} // namespace guildstate
