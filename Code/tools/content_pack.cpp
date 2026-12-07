/*
 * content-pack: legacy content converter, verifier and linter.
 */

#include "content/ClientArtifacts.h"
#include "content/ClientSalts.h"
#include "content/Convert.h"
#include "content/Loader.h"
#include "content/Manifest.h"
#include "Version.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

struct Arguments
{
	std::string command;
	std::string source;
	std::string output;
	std::string content;
	bool dry_run = false;
	bool overwrite = false;
	bool client = false;
	bool help = false;
};

void Usage()
{
	std::printf(
		"content-pack - versioned content pack tooling\n"
		"\n"
		"  content-pack migrate --source <legacy root> --output <pack root>\n"
		"                        [--dry-run] [--overwrite]\n"
		"  content-pack verify  --source <legacy root> --content <pack root>\n"
		"  content-pack lint    --content <pack root>\n"
		"  content-pack build --client --content <pack root> --output <dir>\n"
		"                        (ItemList.bin, SkillData.bin, ItemCSum.h,\n"
		"                         SkillCSum.h, UI/strdef.bin, InitItem.bin)\n"
		"\n"
		"The legacy root holds ItemEffect.h, Guilds.txt, InitItem.csv,\n"
		"LevelItem.txt, itemlist.csv, extraitem.csv, SkillData.csv,\n"
		"Language.txt, MobName.txt, NPCGener.txt, npc/, Boss/, boss/,\n"
		"BaseSummon/, BaseMob/, heightmap.dat, AttributeMap.dat and\n"
		"Settings/{SancRate,QuestsRate,CompRate,CastleQuest,MobMerc}.txt.\n");
}

bool ParseArguments(int argc, char **argv, Arguments *arguments)
{
	if (argc < 2)
		return false;

	arguments->command = argv[1];

	if (arguments->command == "--help" || arguments->command == "-h")
	{
		arguments->help = true;
		return true;
	}

	for (int i = 2; i < argc; ++i)
	{
		const std::string argument = argv[i];

		if (argument == "--dry-run")
			arguments->dry_run = true;
		else if (argument == "--overwrite")
			arguments->overwrite = true;
		else if (argument == "--client")
			arguments->client = true;
		else if (argument == "--help" || argument == "-h")
			arguments->help = true;
		else if (argument == "--source" && i + 1 < argc)
			arguments->source = argv[++i];
		else if (argument == "--output" && i + 1 < argc)
			arguments->output = argv[++i];
		else if (argument == "--content" && i + 1 < argc)
			arguments->content = argv[++i];
		else
		{
			std::fprintf(stderr, "content-pack: unknown argument %s\n",
				argument.c_str());
			return false;
		}
	}

	return true;
}

int Migrate(const Arguments &arguments)
{
	if (arguments.source.empty() || arguments.output.empty())
	{
		std::fprintf(stderr,
			"content-pack migrate: --source and --output are required\n");
		return EXIT_FAILURE;
	}

	content::ConvertResult result;

	if (!content::ConvertLegacy(arguments.source, &result))
	{
		for (const content::RecordReport &report : result.reports)
		{
			std::printf("%s %s %s %s\n", report.status.c_str(),
				report.file.c_str(), report.record.c_str(),
				report.message.c_str());
		}

		std::printf("mapped=%d defaulted=%d rejected=%d\n", result.mapped,
			result.defaulted, result.rejected);
		std::fprintf(stderr, "content-pack migrate: %s\n", result.error.c_str());
		return EXIT_FAILURE;
	}

	for (const content::RecordReport &report : result.reports)
	{
		std::printf("%s %s %s %s\n", report.status.c_str(),
			report.file.c_str(), report.record.c_str(),
			report.message.c_str());
	}

	std::printf("mapped=%d defaulted=%d rejected=%d\n", result.mapped,
		result.defaulted, result.rejected);

	if (arguments.dry_run)
	{
		std::printf("dry run: no pack files written\n");
		return EXIT_SUCCESS;
	}

	std::string error;

	if (!content::WritePackSet(result.snapshot, arguments.output,
			arguments.overwrite, &error))
	{
		std::fprintf(stderr, "content-pack migrate: %s\n", error.c_str());
		return EXIT_FAILURE;
	}

	const content::ClientSalts salts
		= content::CaptureClientSalts(arguments.source);

	if (!salts.item_present || !salts.skill_present)
	{
		std::printf("warning: no legacy client artifact salt found; using %d\n",
			content::kDefaultClientSalt);
	}

	if (!content::WriteClientSalts(arguments.output, salts,
			arguments.overwrite, &error))
	{
		std::fprintf(stderr, "content-pack migrate: %s\n", error.c_str());
		return EXIT_FAILURE;
	}

	std::printf("wrote %s\n", arguments.output.c_str());
	return EXIT_SUCCESS;
}

int Build(const Arguments &arguments)
{
	if (!arguments.client)
	{
		std::fprintf(stderr,
			"content-pack build: --client is the only supported build\n");
		return EXIT_FAILURE;
	}

	if (arguments.content.empty() || arguments.output.empty())
	{
		std::fprintf(stderr,
			"content-pack build: --content and --output are required\n");
		return EXIT_FAILURE;
	}

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;
	const std::string manifestPath = content::ResolvePath(arguments.content,
		"manifest.toml");

	if (!content::LoadSnapshotForAll(arguments.content, manifestPath, true,
			&snapshot, &diagnostic))
	{
		std::fprintf(stderr, "content-pack build: %s\n",
			diagnostic.Text().c_str());
		return EXIT_FAILURE;
	}

	content::ClientSalts salts;
	std::string error;

	if (!content::LoadClientSalts(arguments.content, &salts, &error))
	{
		std::fprintf(stderr, "content-pack build: %s\n", error.c_str());
		return EXIT_FAILURE;
	}

	if (!salts.item_present || !salts.skill_present)
	{
		std::printf("warning: client.toml has no explicit salt; using %d\n",
			content::kDefaultClientSalt);
	}

	if (!content::WriteClientArtifacts(snapshot, salts, arguments.output,
			&error))
	{
		std::fprintf(stderr, "content-pack build: %s\n", error.c_str());
		return EXIT_FAILURE;
	}

	std::printf("wrote ItemList.bin, SkillData.bin, ItemCSum.h, SkillCSum.h, "
		"UI/strdef.bin and InitItem.bin to %s\n", arguments.output.c_str());
	return EXIT_SUCCESS;
}

int Verify(const Arguments &arguments)
{
	if (arguments.source.empty() || arguments.content.empty())
	{
		std::fprintf(stderr,
			"content-pack verify: --source and --content are required\n");
		return EXIT_FAILURE;
	}

	std::string error;

	if (!content::VerifyPackSet(arguments.source, arguments.content, &error))
	{
		std::fprintf(stderr, "content-pack verify: %s\n", error.c_str());
		return EXIT_FAILURE;
	}

	std::printf("content verify: no mismatch\n");
	return EXIT_SUCCESS;
}

int Lint(const Arguments &arguments)
{
	if (arguments.content.empty())
	{
		std::fprintf(stderr, "content-pack lint: --content is required\n");
		return EXIT_FAILURE;
	}

	std::string error;
	std::vector<std::string> warnings;

	if (!content::LintPackSet(arguments.content, &error, &warnings))
	{
		std::fprintf(stderr, "content-pack lint: %s\n", error.c_str());
		return EXIT_FAILURE;
	}

	for (const std::string &warning : warnings)
		std::printf("warning: %s\n", warning.c_str());

	std::printf("content lint: ok\n");
	return EXIT_SUCCESS;
}

} // namespace

int main(int argc, char **argv)
{
	if (w2pp::PrintVersionIfRequested(argc, argv, "content-pack"))
		return EXIT_SUCCESS;

	Arguments arguments;

	if (!ParseArguments(argc, argv, &arguments) || arguments.help)
	{
		Usage();
		return arguments.help ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	if (arguments.command == "migrate")
		return Migrate(arguments);

	if (arguments.command == "verify")
		return Verify(arguments);

	if (arguments.command == "lint")
		return Lint(arguments);

	if (arguments.command == "build")
		return Build(arguments);

	std::fprintf(stderr, "content-pack: unknown command %s\n",
		arguments.command.c_str());
	Usage();
	return EXIT_FAILURE;
}
