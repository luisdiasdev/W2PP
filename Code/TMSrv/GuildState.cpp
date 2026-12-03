#include "GuildState.h"

#include "ProcessClientMessage.h"
#include "Server.h"

#include "../net/Connection.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace guildstate
{
namespace
{

bool g_ready = false;
bool g_staging = false;
long long g_revision = 0;

bool g_dirty = false;
unsigned int g_lastSend = 0;

MSG_GuildStateSnapshot g_stagedState;
std::vector<MSG_GuildInfo> g_stagedInfo;
std::vector<MSG_STANDARDPARM2> g_stagedWar;
std::vector<MSG_STANDARDPARM2> g_stagedAlly;
std::vector<MSG_GuildName> g_stagedNames;

std::map<int, std::string> g_nameOverrides;

void ClearStaging()
{
	g_staging = false;
	g_stagedInfo.clear();
	g_stagedWar.clear();
	g_stagedAlly.clear();
	g_stagedNames.clear();
	g_nameOverrides.clear();
	std::memset(&g_stagedState, 0, sizeof(g_stagedState));
}

void ApplyName(int guild, const char *name)
{
	const int server = guild / MAX_GUILD;
	const int local = guild & (MAX_GUILD - 1);

	if (guild < 0 || guild >= 65536)
		return;

	if (local < 0 || local >= MAX_GUILD || server != ServerIndex)
		return;

	if (ServerGroup < 0 || ServerGroup >= MAX_SERVERGROUP)
		return;

	if (ServerIndex < 0 || ServerIndex >= 16)
		return;

	char *target = g_pGuildName[ServerGroup][ServerIndex][local];
	std::memset(target, 0, GUILDNAME_LENGTH);
	std::strncpy(target, name, GUILDNAME_LENGTH - 1);
}

bool SendUpdate()
{
	if (!DBServerSocket.IsOpen())
		return false;

	MSG_GuildStateUpdate message;
	std::memset(&message, 0, sizeof(message));
	message.Type = _MSG_GuildStateUpdate;
	message.Size = sizeof(message);
	message.ID = 0;
	message.Group = ServerGroup;
	message.Server = ServerIndex;
	message.Revision = g_revision;
	message.GuildCounter = GuildCounter;

	for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
	{
		message.ChargeGuild[zone] = g_pGuildZone[zone].ChargeGuild;
		message.ChallengeGuild[zone] = g_pGuildZone[zone].ChallangeGuild;
		message.CityTax[zone] = g_pGuildZone[zone].CityTax;
		message.Clan[zone] = g_pGuildZone[zone].Clan;
		message.Victory[zone] = g_pGuildZone[zone].Victory;
		message.ChallengeMoney[zone] = pChallangerMoney[zone];

		if (ServerIndex >= 0 && ServerIndex < MAX_SERVER)
			ChargedGuildList[ServerIndex][zone] = g_pGuildZone[zone].ChargeGuild;
	}

	std::memcpy(message.ChargedGuildList, ChargedGuildList,
		sizeof(message.ChargedGuildList));

	DBServerSocket.SendOneMessage((char *)&message, sizeof(message));
	return true;
}

} // namespace

bool Ready()
{
	return g_ready;
}

bool Staging()
{
	return g_staging;
}

void Reset()
{
	g_ready = false;
	g_dirty = false;
	g_revision = 0;
	ClearStaging();
}

void OnSnapshot(const MSG_GuildStateSnapshot &message)
{
	if (message.Group != ServerGroup || message.Server != ServerIndex)
	{
		char temp[256];
		std::snprintf(temp, sizeof(temp),
			"err,guild snapshot scope group %d server %d for %d/%d",
			message.Group, message.Server, ServerGroup, ServerIndex);
		Log(temp, "-system", 0);
		return;
	}

	ClearStaging();
	g_ready = false;
	g_dirty = false;
	g_staging = true;
	g_stagedState = message;

	char temp[256];
	std::snprintf(temp, sizeof(temp),
		"sys,guild snapshot received group %d server %d revision %lld",
		message.Group, message.Server, message.Revision);
	Log(temp, "-system", 0);
}

void OnGuildInfo(const MSG_GuildInfo &message)
{
	if (g_staging)
	{
		g_stagedInfo.push_back(message);
		return;
	}

	if (!g_ready || message.Guild <= 0 || message.Guild >= 65536)
		return;

	GuildInfo[message.Guild] = message.GuildInfo;
}

void OnWar(const MSG_STANDARDPARM2 &message)
{
	if (g_staging)
	{
		g_stagedWar.push_back(message);
		return;
	}

	if (!g_ready || message.Parm1 <= 0 || message.Parm1 >= 65536)
		return;

	g_pGuildWar[message.Parm1] = static_cast<unsigned short>(message.Parm2);
}

void OnAlly(const MSG_STANDARDPARM2 &message)
{
	if (g_staging)
	{
		g_stagedAlly.push_back(message);
		return;
	}

	if (!g_ready || message.Parm1 <= 0 || message.Parm1 >= 65536)
		return;

	g_pGuildAlly[message.Parm1] = static_cast<unsigned short>(message.Parm2);
}

void OnName(const MSG_GuildName &message)
{
	if (message.Group != ServerGroup || message.Server != ServerIndex)
		return;

	if (message.Guild < 0 || message.Guild >= 65536
		|| message.Guild / MAX_GUILD != message.Server)
		return;

	char name[GUILDNAME_LENGTH];
	std::memset(name, 0, sizeof(name));
	std::strncpy(name, message.Name, GUILDNAME_LENGTH - 1);

	if (g_staging)
	{
		g_stagedNames.push_back(message);
		return;
	}

	if (!g_ready)
		return;

	g_nameOverrides[message.Guild] = name;
	ApplyName(message.Guild, name);
}

void OnReady(const MSG_GuildStateReady &message)
{
	if (!g_staging)
	{
		Log("err,guild ready without a snapshot", "-system", 0);
		return;
	}

	if (message.Group != ServerGroup || message.Server != ServerIndex)
	{
		Log("err,guild ready for another scope", "-system", 0);
		ClearStaging();
		return;
	}

	if (message.Result != 0)
	{
		char temp[256];
		std::snprintf(temp, sizeof(temp),
			"err,guild state unavailable group %d server %d; actions disabled",
			message.Group, message.Server);
		Log(temp, "-system", 0);
		ClearStaging();
		g_ready = false;
		return;
	}

	if (message.Revision != g_stagedState.Revision)
	{
		Log("err,guild ready revision mismatch", "-system", 0);
		ClearStaging();
		return;
	}

	std::memset(GuildInfo, 0, sizeof(GuildInfo));
	std::memset(g_pGuildWar, 0, sizeof(g_pGuildWar));
	std::memset(g_pGuildAlly, 0, sizeof(g_pGuildAlly));

	GuildCounter = g_stagedState.GuildCounter;

	for (int zone = 0; zone < MAX_GUILDZONE; ++zone)
	{
		g_pGuildZone[zone].ChargeGuild = g_stagedState.ChargeGuild[zone];
		g_pGuildZone[zone].ChallangeGuild = g_stagedState.ChallengeGuild[zone];
		g_pGuildZone[zone].CityTax = g_stagedState.CityTax[zone];
		g_pGuildZone[zone].Clan = g_stagedState.Clan[zone];
		g_pGuildZone[zone].Victory = g_stagedState.Victory[zone];
		pChallangerMoney[zone] = g_stagedState.ChallengeMoney[zone];
	}

	std::memcpy(ChargedGuildList, g_stagedState.ChargedGuildList,
		sizeof(ChargedGuildList));

	for (const MSG_GuildInfo &info : g_stagedInfo)
	{
		if (info.Guild > 0 && info.Guild < 65536)
			GuildInfo[info.Guild] = info.GuildInfo;
	}

	for (const MSG_STANDARDPARM2 &war : g_stagedWar)
	{
		if (war.Parm1 > 0 && war.Parm1 < 65536)
			g_pGuildWar[war.Parm1] = static_cast<unsigned short>(war.Parm2);
	}

	for (const MSG_STANDARDPARM2 &ally : g_stagedAlly)
	{
		if (ally.Parm1 > 0 && ally.Parm1 < 65536)
			g_pGuildAlly[ally.Parm1] = static_cast<unsigned short>(ally.Parm2);
	}

	// The pack remains the default name source; snapshot rows are overrides.
	BASE_InitializeGuildName();

	for (const MSG_GuildName &name : g_stagedNames)
	{
		if (name.Guild < 0 || name.Guild >= 65536
			|| name.Guild / MAX_GUILD != ServerIndex)
			continue;

		char text[GUILDNAME_LENGTH];
		std::memset(text, 0, sizeof(text));
		std::strncpy(text, name.Name, GUILDNAME_LENGTH - 1);

		g_nameOverrides[name.Guild] = text;
		ApplyName(name.Guild, text);
	}

	g_revision = g_stagedState.Revision;
	g_ready = true;
	g_dirty = false;
	g_staging = false;

	char temp[256];
	std::snprintf(temp, sizeof(temp),
		"sys,guild state applied group %d server %d revision %lld counter %d",
		ServerGroup, ServerIndex, g_revision, GuildCounter);
	Log(temp, "-system", 0);
}

void OnAck(const MSG_GuildStateAck &message)
{
	if (message.Group != ServerGroup || message.Server != ServerIndex)
		return;

	if (message.Result == 0)
	{
		if (message.Revision >= g_revision)
			g_dirty = false;

		return;
	}

	if (message.Result == 2)
	{
		char temp[256];
		std::snprintf(temp, sizeof(temp),
			"err,guild state stale revision %lld stored %lld; resyncing",
			message.Revision, message.StoredRevision);
		Log(temp, "-system", 0);
		BeginResync();
		return;
	}

	char temp[256];
	std::snprintf(temp, sizeof(temp),
		"err,guild state write failed revision %lld; retrying",
		message.Revision);
	Log(temp, "-system", 0);
	g_dirty = true;
}

bool MarkDirty()
{
	if (!g_ready)
		return false;

	++g_revision;
	g_dirty = true;
	g_lastSend = CurrentTime;

	if (!SendUpdate())
	{
		Log("err,guild state update: db link closed", "-system", 0);
		return false;
	}

	return true;
}

void Retry()
{
	if (!g_ready)
		return;

	if (!g_dirty)
		return;

	if (CurrentTime - g_lastSend < 5000)
		return;

	g_lastSend = CurrentTime;
	SendUpdate();
}

void BeginResync()
{
	ClearStaging();
	g_ready = false;
	g_dirty = false;
	g_revision = 0;

	if (!DBServerSocket.IsOpen())
		return;

	MSG_STANDARD request;
	std::memset(&request, 0, sizeof(request));
	request.Type = _MSG_GuildStateResync;
	request.Size = sizeof(request);
	request.ID = 0;

	DBServerSocket.SendOneMessage((char *)&request, sizeof(request));
	Log("sys,guild state resync requested", "-system", 0);
}

void ReapplyNameOverrides()
{
	for (const auto &entry : g_nameOverrides)
		ApplyName(entry.first, entry.second.c_str());
}

void RememberGuildName(int guild, const char *name)
{
	if (guild < 0 || guild >= 65536 || name == nullptr)
		return;

	char text[GUILDNAME_LENGTH];
	std::memset(text, 0, sizeof(text));
	std::strncpy(text, name, GUILDNAME_LENGTH - 1);

	g_nameOverrides[guild] = text;
	ApplyName(guild, text);

	if (!DBServerSocket.IsOpen())
		return;

	MSG_GuildName message;
	std::memset(&message, 0, sizeof(message));
	message.Type = _MSG_GuildName;
	message.Size = sizeof(message);
	message.ID = 0;
	message.Group = ServerGroup;
	message.Server = ServerIndex;
	message.Guild = guild;
	std::strncpy(message.Name, text, GUILDNAME_LENGTH - 1);

	DBServerSocket.SendOneMessage((char *)&message, sizeof(message));
}

} // namespace guildstate
