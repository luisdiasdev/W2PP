/*
 * settings-migrate: converts a legacy runtime tree into settings.toml plus one
 * runtime overrides document per process. Legacy files are read, never modified
 * or deleted.
 *
 * usage:
 *   settings-migrate --source <legacy tree> [--output <dir>] [--dry-run]
 */

#include "../config/LegacyMigration.h"
#include "../config/RuntimeSettings.h"
#include "Version.h"

#include <cstdio>
#include <string>

namespace
{

void PrintUsage()
{
	std::printf(
		"usage: settings-migrate --source <legacy tree> [options]\n"
		"\n"
		"  --source <dir>   legacy runtime tree (Config.txt, serverlist.txt,\n"
		"                   localip.txt, biserver.txt, redirect.txt,\n"
		"                   gameconfig.txt)\n"
		"  --output <dir>   destination directory (default: the source tree)\n"
		"  --dry-run        report without writing settings.toml and the two\n"
		"                   runtime overrides documents\n"
		"  --help           show this text\n"
		"\n"
		"The redirect client password is never copied: set\n"
		"W2PP_REDIRECT_PASSWORD before migrating a tree with redirect.txt.\n");
}

} // namespace

int main(int argc, char **argv)
{
	if (w2pp::PrintVersionIfRequested(argc, argv, "settings-migrate"))
		return EXIT_SUCCESS;

	config::MigrationOptions options;

	for (int i = 1; i < argc; ++i)
	{
		const std::string argument = argv[i];

		if (argument == "--help" || argument == "-h")
		{
			PrintUsage();
			return 0;
		}
		if (argument == "--source" && i + 1 < argc)
			options.source = argv[++i];
		else if (argument == "--output" && i + 1 < argc)
			options.output = argv[++i];
		else if (argument == "--dry-run")
			options.dry_run = true;
		else
		{
			std::fprintf(stderr, "settings-migrate: unknown argument %s\n",
				argument.c_str());
			PrintUsage();
			return 2;
		}
	}

	if (options.source.empty())
	{
		PrintUsage();
		return 2;
	}

	const config::MigrationResult result = config::MigrateLegacy(options,
		config::ProcessEnvironment());

	for (const config::MigrationEntry &entry : result.entries)
		std::printf("%s\n", entry.Text().c_str());

	std::printf("%s\n", result.Summary().c_str());

	if (!result.success)
	{
		if (!result.error.empty())
			std::fprintf(stderr, "settings-migrate: %s\n", result.error.c_str());

		return 1;
	}

	if (result.wrote_settings || result.wrote_db_runtime
		|| result.wrote_tm_runtime)
	{
		const std::string output = options.output.empty()
			? options.source : options.output;

		std::printf("wrote %s/settings.toml, %s/%s and %s/%s\n",
			output.c_str(), output.c_str(),
			config::RuntimeFileName(config::ProcessKind::DbServer),
			output.c_str(),
			config::RuntimeFileName(config::ProcessKind::GameServer));
	}

	return 0;
}
