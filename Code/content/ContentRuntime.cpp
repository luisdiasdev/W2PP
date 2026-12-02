#include "ContentRuntime.h"

#include "LegacyApply.h"
#include "Loader.h"
#include "Manifest.h"
#include "Packs.h"

#include <filesystem>

namespace content
{
namespace
{

Snapshot g_snapshot;
bool g_loaded = false;
config::ContentSettings g_content;
std::string g_manifest_path;
std::string g_pack_root;

const ManifestEntry *FindGuildEntry()
{
	for (const ManifestEntry &entry : g_snapshot.manifest)
	{
		if (entry.id == PackId::Guilds)
			return &entry;
	}

	return nullptr;
}

const ManifestEntry *FindPackEntry(PackId id)
{
	for (const ManifestEntry &entry : g_snapshot.manifest)
	{
		if (entry.id == id)
			return &entry;
	}

	return nullptr;
}

// Loads one pack into a copy of the snapshot and validates the result. The
// committed snapshot changes only when loading succeeds.
bool ReloadPack(PackId id, std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!g_loaded)
	{
		if (error != nullptr)
			*error = "content has not been loaded";

		return false;
	}

	const ManifestEntry *entry = FindPackEntry(id);

	if (entry == nullptr)
	{
		if (error != nullptr)
			*error = std::string("manifest has no ") + PackIdName(id)
				+ " pack";

		return false;
	}

	Snapshot next = g_snapshot;
	Diagnostic diagnostic;

	if (!LoadSinglePack(g_pack_root, *entry, g_content.verify_hashes, &next,
			&diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return false;
	}

	if (!ValidateReferences(next, &diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return false;
	}

	g_snapshot = std::move(next);
	return true;
}

} // namespace

bool Load(const config::Settings &settings, Process process,
	std::string *error)
{
	if (error != nullptr)
		error->clear();

	const std::string root = settings.content.root;
	const std::string manifestPath = ResolvePath(root,
		settings.content.manifest);
	Diagnostic diagnostic;
	Snapshot loaded;

	if (!LoadSnapshot(root, manifestPath, process,
			settings.content.verify_hashes, &loaded, &diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return false;
	}

	g_snapshot = std::move(loaded);
	g_content = settings.content;
	g_manifest_path = manifestPath;
	g_pack_root = std::filesystem::path(manifestPath).parent_path().string();
	g_loaded = true;
	return true;
}

bool Apply(std::string *error)
{
	if (!g_loaded)
	{
		if (error != nullptr)
			*error = "content has not been loaded";

		return false;
	}

	return ApplyShared(g_snapshot, error);
}

bool Loaded()
{
	return g_loaded;
}

const Snapshot &Current()
{
	return g_snapshot;
}

std::string VersionText()
{
	if (!g_loaded)
		return "content not loaded";

	return "content version " + std::to_string(g_snapshot.content_version)
		+ " from " + g_manifest_path;
}

const std::string &ManifestPath()
{
	return g_manifest_path;
}

bool ReloadGuilds(std::string *error)
{
	if (error != nullptr)
		error->clear();

	if (!g_loaded)
	{
		if (error != nullptr)
			*error = "content has not been loaded";

		return false;
	}

	const ManifestEntry *entry = FindGuildEntry();

	if (entry == nullptr)
	{
		if (error != nullptr)
			*error = "manifest has no guilds pack";

		return false;
	}

	Snapshot next = g_snapshot;
	Diagnostic diagnostic;

	if (!LoadSinglePack(g_pack_root, *entry, g_content.verify_hashes,
			&next, &diagnostic))
	{
		if (error != nullptr)
			*error = diagnostic.Text();

		return false;
	}

	if (!ApplyGuilds(next, error))
		return false;

	g_snapshot = std::move(next);
	return true;
}

bool RejectReload(const char *pack, std::string *error)
{
	if (error != nullptr)
	{
		*error = std::string("content pack ") + (pack != nullptr ? pack : "")
			+ " is boot-only; restart the server to reload it";
	}

	return false;
}

bool ReloadSpawns(std::string *error)
{
	return ReloadPack(PackId::Spawns, error);
}

bool ReloadBaseMobs(std::string *error)
{
	return ReloadPack(PackId::BaseMobs, error);
}

bool ReloadMerchants(std::string *error)
{
	return ReloadPack(PackId::Merchants, error);
}

} // namespace content
