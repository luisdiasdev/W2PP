#include "Loader.h"

#include "Manifest.h"
#include "Packs.h"
#include "Sha256.h"
#include "Toml.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace content
{
namespace
{

bool ReadFile(const std::string &path, std::string *text,
	Diagnostic *diagnostic, const std::string &pack)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
	{
		return detail::Fail(diagnostic, pack, path, std::string(), "file",
			"cannot open the pack file");
	}

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	*text = buffer.str();
	return true;
}

const ManifestEntry *FindEntry(const Snapshot &snapshot, PackId id)
{
	for (const ManifestEntry &entry : snapshot.manifest)
	{
		if (entry.id == id)
			return &entry;
	}

	return nullptr;
}

void MergePack(PackId id, Snapshot *target, Snapshot *parsed)
{
	switch (id)
	{
	case PackId::Effects:
		target->effects = std::move(parsed->effects);
		target->has_effects = true;
		break;

	case PackId::Rates:
		target->rates = parsed->rates;
		target->has_rates = true;
		break;

	case PackId::Guilds:
		target->guilds = std::move(parsed->guilds);
		target->has_guilds = true;
		break;

	case PackId::InitItems:
		target->init_items = std::move(parsed->init_items);
		target->has_init_items = true;
		break;

	case PackId::LevelItems:
		target->level_items = std::move(parsed->level_items);
		target->has_level_items = true;
		break;

	case PackId::CastleQuests:
		target->castle_quests = std::move(parsed->castle_quests);
		target->has_castle_quests = true;
		break;

	case PackId::Items:
		target->items = std::move(parsed->items);
		target->has_items = true;
		break;

	case PackId::Skills:
		target->skills = std::move(parsed->skills);
		target->has_skills = true;
		break;

	case PackId::Messages:
		target->messages = std::move(parsed->messages);
		target->has_messages = true;
		break;

	case PackId::MobNames:
		target->mob_names = std::move(parsed->mob_names);
		target->has_mob_names = true;
		break;

	case PackId::Mobs:
		target->mobs = std::move(parsed->mobs);
		target->has_mobs = true;
		break;

	case PackId::Summons:
		target->summons = std::move(parsed->summons);
		target->has_summons = true;
		break;

	case PackId::BaseMobs:
		target->base_mobs = std::move(parsed->base_mobs);
		target->has_base_mobs = true;
		break;

	case PackId::Spawns:
		target->spawns = std::move(parsed->spawns);
		target->has_spawns = true;
		break;

	case PackId::Merchants:
		target->merchants = std::move(parsed->merchants);
		target->has_merchants = true;
		break;

	case PackId::Maps:
		target->maps = std::move(parsed->maps);
		target->has_maps = true;
		break;

	case PackId::Unknown:
		break;
	}
}

bool LoadEntry(const std::string &root, const ManifestEntry &entry,
	bool verifyHashes, Snapshot *snapshot, Diagnostic *diagnostic)
{
	const std::string pack = PackIdName(entry.id);
	const std::string path = ResolvePath(root, entry.file);
	std::string text;

	if (!ReadFile(path, &text, diagnostic, pack))
		return false;

	if (verifyHashes)
	{
		const std::string actual = Sha256Hex(text);

		if (actual != entry.sha256)
		{
			return detail::Fail(diagnostic, pack, path, std::string(), "sha256",
				"hash mismatch: expected " + entry.sha256 + ", actual "
					+ actual);
		}
	}

	Snapshot parsed;

	if (!ParsePackText(entry.id, text, path, &parsed, diagnostic))
		return false;

	const std::int32_t records = RecordCount(entry.id, parsed);

	if (records != entry.records)
	{
		return detail::Fail(diagnostic, pack, path, std::string(), "records",
			"manifest declares " + std::to_string(entry.records)
				+ " records, the pack contains " + std::to_string(records));
	}

	MergePack(entry.id, snapshot, &parsed);
	return true;
}

bool LoadRequired(const std::string &root, Process process, bool verifyHashes,
	Snapshot *snapshot, Diagnostic *diagnostic)
{
	for (PackId id : kPackOrder)
	{
		if (!RequiredFor(id, process))
			continue;

		const ManifestEntry *entry = FindEntry(*snapshot, id);

		if (entry == nullptr)
		{
			std::string accepted;

			for (PackId required : kPackOrder)
			{
				if (!RequiredFor(required, process))
					continue;

				if (!accepted.empty())
					accepted += ", ";

				accepted += PackIdName(required);
			}

			return detail::Fail(diagnostic, PackIdName(id),
				snapshot->manifest_path, std::string(), "pack",
				"required pack is absent from the manifest", accepted);
		}

		bool declared = false;

		for (const std::string &consumer : entry->consumers)
		{
			if (consumer == ProcessName(process))
			{
				declared = true;
				break;
			}
		}

		if (!declared)
		{
			return detail::Fail(diagnostic, PackIdName(id),
				snapshot->manifest_path, PackIdName(id), "consumers",
				"the manifest does not declare this pack for "
					+ std::string(ProcessName(process)));
		}

		if (!LoadEntry(root, *entry, verifyHashes, snapshot, diagnostic))
			return false;
	}

	return ValidateReferences(*snapshot, diagnostic);
}

bool LoadAll(const std::string &root, bool verifyHashes, Snapshot *snapshot,
	Diagnostic *diagnostic)
{
	for (const ManifestEntry &entry : snapshot->manifest)
	{
		if (!LoadEntry(root, entry, verifyHashes, snapshot, diagnostic))
			return false;
	}

	return ValidateReferences(*snapshot, diagnostic);
}

} // namespace

bool LoadSnapshot(const std::string &root, const std::string &manifestPath,
	Process process, bool verifyHashes, Snapshot *snapshot,
	Diagnostic *diagnostic)
{
	Snapshot loaded;

	if (!LoadManifest(manifestPath, &loaded, diagnostic))
		return false;

	loaded.manifest_path = manifestPath;

	const std::string packRoot =
		std::filesystem::path(manifestPath).parent_path().string();

	if (!LoadRequired(packRoot, process, verifyHashes, &loaded, diagnostic))
		return false;

	if (snapshot != nullptr)
		*snapshot = std::move(loaded);

	return true;
}

bool LoadSnapshotForAll(const std::string &root,
	const std::string &manifestPath, bool verifyHashes, Snapshot *snapshot,
	Diagnostic *diagnostic)
{
	Snapshot loaded;

	if (!LoadManifest(manifestPath, &loaded, diagnostic))
		return false;

	loaded.manifest_path = manifestPath;

	const std::string packRoot =
		std::filesystem::path(manifestPath).parent_path().string();

	if (!LoadAll(packRoot, verifyHashes, &loaded, diagnostic))
		return false;

	if (snapshot != nullptr)
		*snapshot = std::move(loaded);

	return true;
}

bool LoadSinglePack(const std::string &root, const ManifestEntry &entry,
	bool verifyHashes, Snapshot *snapshot, Diagnostic *diagnostic)
{
	if (snapshot == nullptr)
		return false;

	return LoadEntry(root, entry, verifyHashes, snapshot, diagnostic);
}

} // namespace content
