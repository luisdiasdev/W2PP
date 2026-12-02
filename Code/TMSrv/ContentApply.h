/*
 * TMSrv-only content tables (mobs, summons, spawns, level items and castle
 * quests).
 */

#ifndef W2PP_TMSRV_CONTENTAPPLY_H
#define W2PP_TMSRV_CONTENTAPPLY_H

#include "content/Types.h"

#include <string>

// Applies every TMSrv pack into the legacy globals. Called once at boot,
// before Reboot() builds the world.
bool ApplyTmsrvContent(const content::Snapshot &snapshot, std::string *error);

// Reloads the spawns pack, validates it, then replaces the generator table.
// A failed reload keeps the previous generators in use.
bool ReloadTmsrvSpawns(std::string *error);

// Reloads the merchants pack, validates it against the current spawns and
// replaces the merchant table only on success. Stock resets from the pack.
bool ReloadTmsrvMerchants(std::string *error);

#endif
