/*
 * Legacy -> consolidated settings migration.
 *
 * Reads a legacy runtime tree (Config.txt, serverlist.txt, localip.txt,
 * biserver.txt, redirect.txt, gameconfig.txt) and writes settings.toml plus one
 * runtime overrides document per process. Legacy files are only read, never
 * modified or deleted.
 */

#ifndef W2PP_CONFIG_LEGACY_MIGRATION_H
#define W2PP_CONFIG_LEGACY_MIGRATION_H

#include "Settings.h"

#include <string>
#include <vector>

namespace config
{

enum class MigrationStatus
{
	Mapped,
	Defaulted,
	Rejected
};

struct MigrationEntry
{
	MigrationStatus status = MigrationStatus::Mapped;
	std::string key;
	std::string value;
	std::string source;
	std::string note;

	std::string Text() const;
};

struct MigrationOptions
{
	std::string source;   // legacy runtime tree
	std::string output;   // destination directory (defaults to `source`)
	bool dry_run = false;
};

struct MigrationResult
{
	bool success = false;
	bool wrote_settings = false;
	bool wrote_db_runtime = false;
	bool wrote_tm_runtime = false;
	std::vector<MigrationEntry> entries;
	std::string error;

	std::int32_t Mapped() const;
	std::int32_t Defaulted() const;
	std::int32_t Rejected() const;
	std::string Summary() const;
};

/*
 * Converts a legacy tree. Refuses to overwrite an existing settings.toml or
 * runtime overrides document, fails on any rejected legacy value and fails
 * when redirect is enabled without W2PP_REDIRECT_PASSWORD in `env`.
 */
MigrationResult MigrateLegacy(const MigrationOptions &options,
	const Environment &env);

} // namespace config

#endif
