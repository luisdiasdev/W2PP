/*
 * Server-owned runtime overrides (`runtime.toml`).
 *
 * Values the servers change while running are persisted separately from the
 * operator-owned settings document, written with a temp-file-and-rename so an
 * interrupted write keeps the previous complete file.
 */

#ifndef W2PP_CONFIG_RUNTIME_SETTINGS_H
#define W2PP_CONFIG_RUNTIME_SETTINGS_H

#include "Settings.h"

#include <cstdint>
#include <string>

namespace config
{

struct RuntimeOverrides
{
	bool has_sapphire = false;
	std::int32_t sapphire = 8;

	bool has_game = false;
	GameSettings game;
};

struct RuntimeLoadResult
{
	bool ok = false;
	bool present = false;
	RuntimeOverrides overrides;
	Diagnostic diagnostic;
	std::string error;
};

// Loads the process-owned overrides document. A missing file is not an error
// (`present = false`).
RuntimeLoadResult LoadRuntime(const std::string &path);

// File name of the process-owned overrides document inside the runtime root.
// DBSrv and TMSrv each own a file, so neither process can lose the other's
// values to a concurrent read-modify-write. The importer shares the DBSrv
// document because it writes the same values DBSrv reads.
const char *RuntimeFileName(ProcessKind kind);

// Writes the whole overrides document atomically.
bool SaveRuntime(const RuntimeOverrides &overrides, const std::string &path,
	std::string *error);

// Loads, updates one section and writes atomically. The other section is
// preserved when it was already present.
bool SaveRuntimeSapphire(const std::string &path, std::int32_t sapphire,
	std::string *error);
bool SaveRuntimeGame(const std::string &path, const GameSettings &game,
	std::string *error);

// Overlays the runtime game values on a loaded snapshot.
void ApplyRuntimeGame(const RuntimeOverrides &overrides, Settings *settings);

std::string SerializeRuntime(const RuntimeOverrides &overrides);

} // namespace config

#endif
