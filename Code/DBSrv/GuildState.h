/*
 * DBSrv guild world-state ownership and synchronization.
 *
 * DBSrv is the only process with a guild repository. TMSrv receives a
 * snapshot after _MSG_DBSetIndex and sends revisioned updates; failed
 * metadata writes stay queued and are retried on the process timer.
 */

#ifndef W2PP_DBSRV_GUILDSTATE_H
#define W2PP_DBSRV_GUILDSTATE_H

#include "../Basedef.h"

#include <string>

namespace storage
{
class GuildRepository;
}

namespace guildstate
{

bool Initialize(storage::GuildRepository *repository, int group,
	std::string *error);
void Shutdown();

// Sends the snapshot, guild info/relations/name overrides and the ready marker
// (or a failure marker) for one game-server slot.
bool SendSnapshot(int server);

// Handles a complete revisioned update from a game server and acknowledges it.
void ApplyUpdate(const MSG_GuildStateUpdate &message, int server);

void SaveInfo(int guild, const STRUCT_GUILDINFO &info);
void SaveRelation(int guild, int kind, int target);
void SaveName(const MSG_GuildName &message);
void SaveTransfer(int server, int sequence, int guild);

// Retries repository writes that previously failed.
void FlushPending();

// On-demand GuildChamp view; never mutates guild state.
bool ExportGuildChamp(const std::string &path, int server, std::string *error);

} // namespace guildstate

#endif
