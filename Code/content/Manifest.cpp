#include "Manifest.h"

#include "Toml.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace content
{
namespace
{

bool ReadFile(const std::string &path, std::string *text, Diagnostic *diagnostic)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
	{
		detail::Fail(diagnostic, std::string(), path, std::string(),
			"manifest", "cannot open the content manifest");
		return false;
	}

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	*text = buffer.str();
	return true;
}

bool ParsePackEntry(const toml::table &table, int index,
	const std::string &file, ManifestEntry *entry, Diagnostic *diagnostic)
{
	const std::string record = "pack[" + std::to_string(index) + "]";

	if (!detail::CheckKeys(table,
			{ "id", "file", "records", "sha256", "consumers" },
			std::string(), file, record, diagnostic))
		return false;

	std::string id;
	std::string packFile;
	std::int64_t records = 0;
	std::string sha256;

	if (!detail::GetString(table, "id", true, &id, std::string(), file,
			record, diagnostic))
		return false;

	if (!ParsePackId(id.c_str(), &entry->id))
	{
		std::string accepted;

		for (PackId candidate : kPackOrder)
		{
			if (!accepted.empty())
				accepted += ", ";

			accepted += PackIdName(candidate);
		}

		return detail::Fail(diagnostic, id, file, record, "id",
			"unknown pack id \"" + id + "\"", accepted);
	}

	if (!detail::GetString(table, "file", true, &packFile, id, file, record,
			diagnostic))
		return false;

	if (packFile.empty())
		return detail::Fail(diagnostic, id, file, record, "file",
			"must not be empty");

	const std::filesystem::path relative(packFile);

	if (relative.is_absolute() || packFile.find("..") != std::string::npos)
	{
		return detail::Fail(diagnostic, id, file, record, "file",
			"must be a file name below the content root");
	}

	if (!detail::GetInt(table, "records", 0, 1000000, true, id, file, record,
			&records, diagnostic))
		return false;

	if (!detail::GetString(table, "sha256", true, &sha256, id, file, record,
			diagnostic))
		return false;

	if (!detail::IsHexSha256(sha256))
	{
		return detail::Fail(diagnostic, id, file, record, "sha256",
			"expected a 64-character SHA-256 hex digest");
	}

	const toml::array *consumers = detail::GetArray(table, "consumers", true,
		id, file, record, diagnostic);

	if (consumers == nullptr)
		return false;

	if (consumers->size() == 0)
	{
		return detail::Fail(diagnostic, id, file, record, "consumers",
			"at least one consumer is required", "dbsrv, tmsrv");
	}

	std::set<std::string> seen;

	for (std::size_t i = 0; i < consumers->size(); ++i)
	{
		const std::optional<std::string> name =
			(*consumers)[i].value<std::string>();

		if (!name)
		{
			return detail::Fail(diagnostic, id, file, record,
				"consumers[" + std::to_string(i) + "]",
				"expected a string");
		}

		Process process;

		if (!ParseProcessName(*name, &process))
		{
			return detail::Fail(diagnostic, id, file, record,
				"consumers[" + std::to_string(i) + "]",
				"unknown consumer \"" + *name + "\"", "dbsrv, tmsrv");
		}

		if (!seen.insert(*name).second)
		{
			return detail::Fail(diagnostic, id, file, record,
				"consumers[" + std::to_string(i) + "]",
				"duplicate consumer \"" + *name + "\"");
		}

		entry->consumers.push_back(*name);
	}

	entry->file = packFile;
	entry->records = static_cast<std::int32_t>(records);
	entry->sha256 = sha256;
	return true;
}

} // namespace

std::string ResolvePath(const std::string &root, const std::string &path)
{
	const std::filesystem::path candidate(path);

	if (candidate.is_absolute() || root.empty())
		return path;

	return (std::filesystem::path(root) / candidate).lexically_normal().string();
}

bool ParseManifestText(const std::string &text, const std::string &file,
	Snapshot *snapshot, Diagnostic *diagnostic)
{
	toml::table root;

	try
	{
		root = toml::parse(text, file);
	}
	catch (const toml::parse_error &error)
	{
		detail::Fail(diagnostic, std::string(), file, std::string(),
			"manifest", std::string(error.description()));
		return false;
	}

	if (!detail::CheckKeys(root, { "content_version", "pack" }, std::string(),
			file, "manifest", diagnostic))
		return false;

	std::int64_t version = kContentVersion;

	if (!detail::GetInt(root, "content_version", 1, 1000000000, true,
			std::string(), file, "manifest", &version, diagnostic))
		return false;

	if (version > kContentVersion)
	{
		return detail::Fail(diagnostic, std::string(), file, "manifest",
			"content_version", "content version " + std::to_string(version)
				+ " is newer than this binary supports ("
				+ std::to_string(kContentVersion) + "); upgrade the binary");
	}

	const toml::array *packs = detail::GetArray(root, "pack", true,
		std::string(), file, "manifest", diagnostic);

	if (packs == nullptr)
		return false;

	Snapshot parsed;
	parsed.content_version = static_cast<std::int32_t>(version);
	parsed.manifest_path = file;

	std::set<std::string> ids;

	for (std::size_t i = 0; i < packs->size(); ++i)
	{
		const toml::table *table = (*packs)[i].as_table();
		const std::string record = "pack[" + std::to_string(i) + "]";

		if (table == nullptr)
		{
			detail::Fail(diagnostic, std::string(), file, record,
				"pack", "expected a table");
			return false;
		}

		ManifestEntry entry;

		if (!ParsePackEntry(*table, static_cast<int>(i), file, &entry,
				diagnostic))
			return false;

		if (!ids.insert(PackIdName(entry.id)).second)
		{
			detail::Fail(diagnostic, PackIdName(entry.id), file, record,
				"id", "duplicate pack id");
			return false;
		}

		parsed.manifest.push_back(std::move(entry));
	}

	if (snapshot != nullptr)
		*snapshot = std::move(parsed);

	return true;
}

bool LoadManifest(const std::string &path, Snapshot *snapshot,
	Diagnostic *diagnostic)
{
	std::string text;

	if (!ReadFile(path, &text, diagnostic))
		return false;

	return ParseManifestText(text, path, snapshot, diagnostic);
}

} // namespace content
