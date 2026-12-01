/*
 * Manifest, loader, hash, settings and all-or-nothing tests.
 */

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "config/Settings.h"
#include "content/Loader.h"
#include "content/Manifest.h"
#include "content/Packs.h"
#include "content/Sha256.h"

namespace
{

struct TempDir
{
	TempDir()
	{
		path = std::filesystem::temp_directory_path()
			/ ("w2pp_content_" + std::to_string(
				std::hash<std::string>()(
					std::to_string(std::filesystem::file_time_type::clock::now()
						.time_since_epoch().count()))));
		std::filesystem::create_directories(path);
	}

	~TempDir()
	{
		std::error_code code;
		std::filesystem::remove_all(path, code);
	}

	std::filesystem::path path;
};

void Write(const std::filesystem::path &path, const std::string &text)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

const char *const kEffectsPack = R"([[effect]]
id = 1
name = "EF_LEVEL"
)";

const char *const kGuildsPack = R"([[guild]]
group = 0
server = 0
guild = 1
names = ["Knights"]
)";

const char *const kInitPack = R"([[item]]
ordinal = 0
index = 100
x = 10
y = 20
rotate = 0
)";

std::string PackEntry(const std::string &packId, const std::string &file,
	const std::string &text, int records)
{
	return "[[pack]]\nid = \"" + packId + "\"\nfile = \"" + file
		+ "\"\nrecords = " + std::to_string(records) + "\nsha256 = \""
		+ content::Sha256Hex(text) + "\"\nconsumers = [\"dbsrv\", \"tmsrv\"]\n";
}

std::string ManifestWith(const std::string &packId, const std::string &file,
	const std::string &text, int records)
{
	return "content_version = 1\n\n" + PackEntry(packId, file, text, records);
}

} // namespace

TEST_CASE("manifest accepts a valid document", "[content][manifest]")
{
	const std::string text = ManifestWith("effects", "effects.toml",
		kEffectsPack, 1);

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE(content::ParseManifestText(text, "manifest.toml", &snapshot,
		&diagnostic));
	REQUIRE(snapshot.content_version == 1);
	REQUIRE(snapshot.manifest.size() == 1);
	REQUIRE(snapshot.manifest[0].id == content::PackId::Effects);
	REQUIRE(snapshot.manifest[0].records == 1);
}

TEST_CASE("missing manifest is a diagnostic naming the path",
	"[content][manifest]")
{
	TempDir temp;
	const std::filesystem::path path = temp.path / "missing.toml";

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(content::LoadManifest(path.string(), &snapshot,
		&diagnostic));
	REQUIRE(diagnostic.Text().find(path.string()) != std::string::npos);
}

TEST_CASE("unsupported content version instructs an upgrade",
	"[content][manifest]")
{
	const std::string text = "content_version = 2\n\n[[pack]]\nid = \"effects\"\n"
		"file = \"effects.toml\"\nrecords = 0\nsha256 = \""
		+ std::string(64, '0') + "\"\nconsumers = [\"dbsrv\"]\n";

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(content::ParseManifestText(text, "manifest.toml", &snapshot,
		&diagnostic));
	REQUIRE(diagnostic.message.find("upgrade") != std::string::npos);
}

TEST_CASE("unknown pack id is rejected", "[content][manifest]")
{
	const std::string text = "content_version = 1\n\n[[pack]]\nid = \"bogus\"\n"
		"file = \"bogus.toml\"\nrecords = 0\nsha256 = \""
		+ std::string(64, '0') + "\"\nconsumers = [\"dbsrv\"]\n";

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(content::ParseManifestText(text, "manifest.toml", &snapshot,
		&diagnostic));
	REQUIRE(diagnostic.message.find("unknown pack id") != std::string::npos);
}

TEST_CASE("a required pack absent from the manifest fails the load",
	"[content][loader]")
{
	TempDir temp;
	Write(temp.path / "effects.toml", kEffectsPack);
	Write(temp.path / "manifest.toml", ManifestWith("effects",
		"effects.toml", kEffectsPack, 1));

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(content::LoadSnapshot(temp.path.string(),
		(temp.path / "manifest.toml").string(), content::Process::DbServer,
		false, &snapshot, &diagnostic));
	REQUIRE(diagnostic.pack == "guilds");
	REQUIRE(diagnostic.message.find("absent") != std::string::npos);
}

TEST_CASE("a valid manifest loads every required pack",
	"[content][loader]")
{
	TempDir temp;
	Write(temp.path / "effects.toml", kEffectsPack);
	Write(temp.path / "guilds.toml", kGuildsPack);
	Write(temp.path / "init_items.toml", kInitPack);

	std::string manifest = "content_version = 1\n\n"
		+ PackEntry("effects", "effects.toml", kEffectsPack, 1);
	manifest += "\n";
	manifest += PackEntry("guilds", "guilds.toml", kGuildsPack, 1);
	manifest += "\n";
	manifest += PackEntry("init_items", "init_items.toml", kInitPack, 1);
	Write(temp.path / "manifest.toml", manifest);

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE(content::LoadSnapshot(temp.path.string(),
		(temp.path / "manifest.toml").string(), content::Process::DbServer,
		false, &snapshot, &diagnostic));
	REQUIRE(snapshot.has_effects);
	REQUIRE(snapshot.has_guilds);
	REQUIRE(snapshot.has_init_items);
	REQUIRE(snapshot.effects.size() == 1);
}

TEST_CASE("hash verification accepts the matching pack and rejects a change",
	"[content][loader][hash]")
{
	TempDir temp;
	Write(temp.path / "effects.toml", kEffectsPack);
	Write(temp.path / "guilds.toml", kGuildsPack);
	Write(temp.path / "init_items.toml", kInitPack);

	std::string manifest = "content_version = 1\n\n"
		+ PackEntry("effects", "effects.toml", kEffectsPack, 1)
		+ "\n" + PackEntry("guilds", "guilds.toml", kGuildsPack, 1)
		+ "\n" + PackEntry("init_items", "init_items.toml", kInitPack, 1);
	Write(temp.path / "manifest.toml", manifest);

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE(content::LoadSnapshot(temp.path.string(),
		(temp.path / "manifest.toml").string(), content::Process::DbServer,
		true, &snapshot, &diagnostic));

	Write(temp.path / "guilds.toml", std::string(kGuildsPack)
		+ "\n# changed\n");

	REQUIRE_FALSE(content::LoadSnapshot(temp.path.string(),
		(temp.path / "manifest.toml").string(), content::Process::DbServer,
		true, &snapshot, &diagnostic));
	REQUIRE(diagnostic.message.find("hash mismatch") != std::string::npos);
}

TEST_CASE("a failed load leaves the previous snapshot untouched",
	"[content][loader]")
{
	TempDir temp;
	Write(temp.path / "effects.toml", kEffectsPack);
	Write(temp.path / "guilds.toml", "[[guild]]\ngroup = 99\nserver = 0\n"
		"guild = 1\nnames = [\"Bad\"]\n");
	Write(temp.path / "init_items.toml", kInitPack);

	std::string manifest = "content_version = 1\n\n"
		+ PackEntry("effects", "effects.toml", kEffectsPack, 1)
		+ "\n" + PackEntry("guilds", "guilds.toml",
			"[[guild]]\ngroup = 99\nserver = 0\nguild = 1\nnames = [\"Bad\"]\n",
			1)
		+ "\n" + PackEntry("init_items", "init_items.toml", kInitPack, 1);
	Write(temp.path / "manifest.toml", manifest);

	content::Snapshot snapshot;
	snapshot.has_effects = true;
	snapshot.effects.push_back({ 7, "SENTINEL" });

	content::Diagnostic diagnostic;

	REQUIRE_FALSE(content::LoadSnapshot(temp.path.string(),
		(temp.path / "manifest.toml").string(), content::Process::DbServer,
		false, &snapshot, &diagnostic));
	REQUIRE(snapshot.effects.size() == 1);
	REQUIRE(snapshot.effects[0].name == "SENTINEL");
}

TEST_CASE("settings content section defaults and overrides",
	"[content][settings]")
{
	const std::string base = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"
)";

	config::LoadResult defaults = config::LoadText(base, "settings.toml",
		config::Environment(), config::ProcessKind::GameServer);

	REQUIRE(defaults.ok);
	REQUIRE(defaults.settings.content.root == "../../Common");
	REQUIRE(defaults.settings.content.manifest == "content/manifest.toml");
	REQUIRE_FALSE(defaults.settings.content.verify_hashes);
}

TEST_CASE("resolved content paths follow the configured root",
	"[content][settings]")
{
	const std::string text = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[content]
root = "/srv/content"
manifest = "manifest.toml"
verify_hashes = true

[dbsrv]
host = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"
)";

	config::LoadResult loaded = config::LoadText(text, "settings.toml",
		config::Environment(), config::ProcessKind::GameServer);

	REQUIRE(loaded.ok);
	REQUIRE(loaded.settings.content.root == "/srv/content");
	REQUIRE(loaded.settings.content.manifest == "manifest.toml");
	REQUIRE(loaded.settings.content.verify_hashes);
	REQUIRE(content::ResolvePath(loaded.settings.content.root,
		loaded.settings.content.manifest)
		== (std::filesystem::path("/srv/content") / "manifest.toml")
			.lexically_normal().string());
}
