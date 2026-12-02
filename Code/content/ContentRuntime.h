/*
 * Process-wide content state: load once, apply the validated snapshot, and
 * reload only the guild pack.
 */

#ifndef W2PP_CONTENT_RUNTIME_H
#define W2PP_CONTENT_RUNTIME_H

#include "../config/Settings.h"
#include "Types.h"

#include <string>

namespace content
{

// Loads the manifest and every pack the process requires. Nothing is applied;
// call Apply() after this succeeds.
bool Load(const config::Settings &settings, Process process,
	std::string *error);

// Applies the shared packs to the legacy globals.
bool Apply(std::string *error);

bool Loaded();
const Snapshot &Current();

// "content version N from <manifest>" for the startup log and status text.
std::string VersionText();
const std::string &ManifestPath();

// Rebuilds the guild tables from the current manifest. On failure the previous
// tables stay in use.
bool ReloadGuilds(std::string *error);

// Loads and validates one pack from the current manifest, then commits the
// updated snapshot. On failure the previous snapshot stays in use. The caller
// applies the committed snapshot to its legacy globals.
bool ReloadSpawns(std::string *error);
bool ReloadBaseMobs(std::string *error);
bool ReloadMerchants(std::string *error);

// Boot-only packs reject a reload request with a diagnostic.
bool RejectReload(const char *pack, std::string *error);

} // namespace content

#endif
