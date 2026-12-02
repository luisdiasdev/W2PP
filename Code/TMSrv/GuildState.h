/*
 * TMSrv guild-state synchronization.
 *
 * TMSrv has no database connection. It stages the DBSrv snapshot, applies it
 * atomically on the ready marker, and sends revisioned updates after guild
 * mutations. Guild actions stay disabled until the snapshot is applied.
 */

#ifndef W2PP_TMSRV_GUILDSTATE_H
#define W2PP_TMSRV_GUILDSTATE_H

#include "../Basedef.h"

namespace guildstate
{

bool Ready();
bool Staging();

void Reset();
void OnSnapshot(const MSG_GuildStateSnapshot &message);
void OnGuildInfo(const MSG_GuildInfo &message);
void OnWar(const MSG_STANDARDPARM2 &message);
void OnAlly(const MSG_STANDARDPARM2 &message);
void OnName(const MSG_GuildName &message);
void OnReady(const MSG_GuildStateReady &message);
void OnAck(const MSG_GuildStateAck &message);

// Sends the full current counter/zone/bid state. Returns false when the
// snapshot has not been applied yet.
bool MarkDirty();

// Called from the second timer; resends a dirty state and retries resync.
void Retry();

// Drops readiness and asks DBSrv for a fresh snapshot.
void BeginResync();

// Reapplies runtime name overrides after guilds.toml is (re)loaded.
void ReapplyNameOverrides();

// Caches and sends a runtime-created guild name.
void RememberGuildName(int guild, const char *name);

} // namespace guildstate

#endif
