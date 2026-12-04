/*
 * Map pack: sidecar parsing/verification, grid application, DBSrv isolation
 * and legacy migration.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "content/Convert.h"
#include "content/Loader.h"
#include "content/MapData.h"
#include "content/Packs.h"
#include "content/Sha256.h"

namespace
{

namespace fs = std::filesystem;

struct TempDir
{
	TempDir()
	{
		static int counter = 0;
		path = std::filesystem::temp_directory_path()
			/ ("w2pp_map_" + std::to_string(++counter) + "_"
				+ std::to_string(std::hash<std::string>()(
					std::to_string(std::filesystem::file_time_type::clock()
						.now().time_since_epoch().count()))));
		std::filesystem::create_directories(path);
	}

	~TempDir()
	{
		std::error_code code;
		std::filesystem::remove_all(path, code);
	}

	std::filesystem::path path;
};

std::string ReadFile(const std::filesystem::path &path)
{
	std::ifstream stream(path, std::ios::binary);

	if (!stream)
		return std::string();

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	return buffer.str();
}

void WriteText(const std::filesystem::path &path, const std::string &text)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void WriteBinary(const std::filesystem::path &path,
	const std::vector<unsigned char> &bytes)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);

	if (!bytes.empty())
	{
		stream.write(reinterpret_cast<const char *>(bytes.data()),
			static_cast<std::streamsize>(bytes.size()));
	}
}

std::vector<unsigned char> Pattern(std::size_t size, unsigned int seed)
{
	std::vector<unsigned char> bytes(size);

	for (std::size_t i = 0; i < size; ++i)
		bytes[i] = static_cast<unsigned char>((i * 31 + seed) & 0xFF);

	return bytes;
}

std::string MapsToml(const std::vector<unsigned char> &heightmap,
	const std::vector<unsigned char> &attributeMap,
	const std::string &heightmapFile = "maps/world.heightmap",
	const std::string &attributeFile = "maps/world.attribute")
{
	return "[heightmap]\nfile = \"" + heightmapFile + "\"\nsize = "
		+ std::to_string(heightmap.size()) + "\nsha256 = \""
		+ content::Sha256Hex(heightmap.data(), heightmap.size())
		+ "\"\n\n[attribute_map]\nfile = \"" + attributeFile
		+ "\"\nsize = " + std::to_string(attributeMap.size())
		+ "\nsha256 = \""
		+ content::Sha256Hex(attributeMap.data(), attributeMap.size())
		+ "\"\n";
}

struct MapFixture
{
	MapFixture()
		: heightmap(Pattern(content::kHeightmapBytes, 7)),
		  attributeMap(Pattern(content::kAttributeMapBytes, 11))
	{
		Write();
	}

	void Write()
	{
		WriteBinary(dir.path / "maps" / "world.heightmap", heightmap);
		WriteBinary(dir.path / "maps" / "world.attribute", attributeMap);
		WriteText(dir.path / "maps.toml",
			MapsToml(heightmap, attributeMap));
	}

	bool Parse(content::Snapshot *snapshot, content::Diagnostic *diagnostic)
	{
		return content::ParsePackText(content::PackId::Maps,
			ReadFile(dir.path / "maps.toml"),
			(dir.path / "maps.toml").string(), snapshot, diagnostic);
	}

	TempDir dir;
	std::vector<unsigned char> heightmap;
	std::vector<unsigned char> attributeMap;
};

std::string Fixture()
{
	return std::string(W2PP_SOURCE_DIR) + "/tests/fixtures/content/legacy";
}

void CopyLegacyTree(const std::filesystem::path &destination)
{
	std::filesystem::copy(Fixture(), destination,
		std::filesystem::copy_options::recursive);
}

void AddSyntheticMaps(content::Snapshot *snapshot)
{
	snapshot->has_maps = true;
	snapshot->maps.heightmap.file = "maps/world.heightmap";
	snapshot->maps.heightmap.bytes.assign(content::kHeightmapBytes, 0);
	snapshot->maps.attribute_map.file = "maps/world.attribute";
	snapshot->maps.attribute_map.bytes.assign(content::kAttributeMapBytes, 0);
}

} // namespace

TEST_CASE("a valid map pack loads and verifies both sidecars",
	"[content][maps]")
{
	MapFixture fixture;
	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE(fixture.Parse(&snapshot, &diagnostic));
	REQUIRE(snapshot.has_maps);
	REQUIRE(snapshot.maps.heightmap.file == "maps/world.heightmap");
	REQUIRE(snapshot.maps.heightmap.size == content::kHeightmapBytes);
	REQUIRE(snapshot.maps.heightmap.bytes == fixture.heightmap);
	REQUIRE(snapshot.maps.attribute_map.file == "maps/world.attribute");
	REQUIRE(snapshot.maps.attribute_map.size == content::kAttributeMapBytes);
	REQUIRE(snapshot.maps.attribute_map.bytes == fixture.attributeMap);
	REQUIRE(content::RecordCount(content::PackId::Maps, snapshot) == 2);
}

TEST_CASE("a missing map sidecar names the file and expected size",
	"[content][maps]")
{
	MapFixture fixture;
	std::filesystem::remove(fixture.dir.path / "maps" / "world.heightmap");

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(fixture.Parse(&snapshot, &diagnostic));
	REQUIRE_FALSE(snapshot.has_maps);
	REQUIRE(diagnostic.pack == "maps");
	REQUIRE(diagnostic.file.find("world.heightmap") != std::string::npos);
	REQUIRE(diagnostic.message.find(
		std::to_string(content::kHeightmapBytes)) != std::string::npos);
}

TEST_CASE("a resized map sidecar reports declared and actual sizes",
	"[content][maps]")
{
	MapFixture fixture;
	std::vector<unsigned char> resized = fixture.heightmap;
	resized.push_back(0);
	WriteBinary(fixture.dir.path / "maps" / "world.heightmap", resized);

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(fixture.Parse(&snapshot, &diagnostic));
	REQUIRE(diagnostic.file.find("world.heightmap") != std::string::npos);
	REQUIRE(diagnostic.message.find(
		std::to_string(content::kHeightmapBytes)) != std::string::npos);
	REQUIRE(diagnostic.message.find(std::to_string(
		content::kHeightmapBytes + 1)) != std::string::npos);
}

TEST_CASE("a corrupted map sidecar is rejected by its hash",
	"[content][maps]")
{
	MapFixture fixture;
	fixture.heightmap[128] = static_cast<unsigned char>(
		fixture.heightmap[128] ^ 0xFF);
	WriteBinary(fixture.dir.path / "maps" / "world.heightmap",
		fixture.heightmap);

	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	REQUIRE_FALSE(fixture.Parse(&snapshot, &diagnostic));
	REQUIRE(diagnostic.pack == "maps");
	REQUIRE(diagnostic.file.find("world.heightmap") != std::string::npos);
	REQUIRE(diagnostic.message.find("hash mismatch") != std::string::npos);
}

TEST_CASE("map sidecar paths must stay below the pack root",
	"[content][maps]")
{
	MapFixture fixture;
	content::Snapshot snapshot;
	content::Diagnostic diagnostic;

	WriteText(fixture.dir.path / "maps.toml",
		MapsToml(fixture.heightmap, fixture.attributeMap,
			"/absolute.heightmap"));

	REQUIRE_FALSE(fixture.Parse(&snapshot, &diagnostic));
	REQUIRE(diagnostic.message.find("relative") != std::string::npos);

	WriteText(fixture.dir.path / "maps.toml",
		MapsToml(fixture.heightmap, fixture.attributeMap,
			"../heightmap.dat"));

	REQUIRE_FALSE(fixture.Parse(&snapshot, &diagnostic));
	REQUIRE(diagnostic.message.find("relative") != std::string::npos);
}

TEST_CASE("DBSrv does not require or read the map pack",
	"[content][maps][loader]")
{
	REQUIRE_FALSE(content::RequiredFor(content::PackId::Maps,
		content::Process::DbServer));
	REQUIRE(content::RequiredFor(content::PackId::Maps,
		content::Process::GameServer));

	content::ConvertResult converted;
	REQUIRE(content::ConvertLegacy(Fixture(), &converted));
	AddSyntheticMaps(&converted.snapshot);

	TempDir out;
	REQUIRE(content::WritePackSet(converted.snapshot, out.path.string(),
		false, nullptr));

	// Remove the sidecars after generation: DBSrv must not open them.
	std::filesystem::remove(out.path / "maps" / "world.heightmap");
	std::filesystem::remove(out.path / "maps" / "world.attribute");

	content::Snapshot loaded;
	content::Diagnostic diagnostic;

	REQUIRE(content::LoadSnapshot(out.path.string(),
		(out.path / "manifest.toml").string(), content::Process::DbServer,
		true, &loaded, &diagnostic));
	REQUIRE_FALSE(loaded.has_maps);
}

TEST_CASE("map bytes apply to the legacy grid sizes", "[content][maps][apply]")
{
	MapFixture fixture;
	content::Snapshot snapshot;
	content::Diagnostic diagnostic;
	REQUIRE(fixture.Parse(&snapshot, &diagnostic));

	std::vector<char> heightmap(content::kHeightmapBytes);
	std::vector<unsigned char> attributeMap(content::kAttributeMapBytes);
	std::string error;

	REQUIRE(content::ApplyMapData(snapshot.maps, heightmap.data(),
		heightmap.size(), attributeMap.data(), attributeMap.size(), &error));
	REQUIRE(std::memcmp(heightmap.data(), fixture.heightmap.data(),
		fixture.heightmap.size()) == 0);
	REQUIRE(std::memcmp(attributeMap.data(), fixture.attributeMap.data(),
		fixture.attributeMap.size()) == 0);

	std::vector<char> tooSmall(16);
	REQUIRE_FALSE(content::ApplyMapData(snapshot.maps, tooSmall.data(),
		tooSmall.size(), attributeMap.data(), attributeMap.size(), &error));
	REQUIRE(error.find(std::to_string(content::kHeightmapBytes))
		!= std::string::npos);
}

TEST_CASE("migrating a legacy tree copies and verifies the map pack",
	"[content][maps][convert]")
{
	TempDir root;
	const std::filesystem::path legacy = root.path / "legacy";
	CopyLegacyTree(legacy);

	const std::vector<unsigned char> heightmap
		= Pattern(content::kHeightmapBytes, 3);
	const std::vector<unsigned char> attributeMap
		= Pattern(content::kAttributeMapBytes, 5);
	WriteBinary(legacy / "HeightMap.dat", heightmap);
	WriteBinary(legacy / "AttributeMap.dat", attributeMap);

	content::ConvertResult converted;
	REQUIRE(content::ConvertLegacy(legacy.string(), &converted));
	REQUIRE(converted.snapshot.has_maps);

	bool reported = false;

	for (const content::RecordReport &report : converted.reports)
	{
		if (report.status == "mapped" && report.file == "heightmap.dat")
		{
			reported = true;
			REQUIRE(report.record.find("HeightMap.dat") != std::string::npos);
		}
	}

	REQUIRE(reported);

	const std::filesystem::path pack = root.path / "pack";
	std::string error;
	REQUIRE(content::WritePackSet(converted.snapshot, pack.string(), false,
		&error));
	REQUIRE(std::filesystem::exists(pack / "maps" / "world.heightmap"));
	REQUIRE(std::filesystem::exists(pack / "maps" / "world.attribute"));

	const std::string written = ReadFile(pack / "maps" / "world.heightmap");
	REQUIRE(written.size() == heightmap.size());
	REQUIRE(std::memcmp(written.data(), heightmap.data(),
		heightmap.size()) == 0);

	REQUIRE(content::VerifyPackSet(legacy.string(), pack.string(), &error));

	std::vector<unsigned char> corrupted = heightmap;
	corrupted[64] = static_cast<unsigned char>(corrupted[64] ^ 0xFF);
	WriteBinary(pack / "maps" / "world.heightmap", corrupted);
	REQUIRE_FALSE(content::VerifyPackSet(legacy.string(), pack.string(),
		&error));
	REQUIRE(error.find("hash mismatch") != std::string::npos);

	WriteBinary(pack / "maps" / "world.heightmap", heightmap);
	REQUIRE_FALSE(content::WritePackSet(converted.snapshot, pack.string(),
		false, &error));
	REQUIRE(content::WritePackSet(converted.snapshot, pack.string(), true,
		&error));
}

TEST_CASE("conflicting legacy map copies are rejected",
	"[content][maps][convert]")
{
	TempDir root;
	const std::filesystem::path legacy = root.path / "legacy";
	CopyLegacyTree(legacy);

	const std::vector<unsigned char> heightmap
		= Pattern(content::kHeightmapBytes, 3);
	std::vector<unsigned char> conflict = heightmap;
	conflict[0] = static_cast<unsigned char>(conflict[0] ^ 0xFF);

	WriteBinary(legacy / "HeightMap.dat", heightmap);
	WriteBinary(legacy / "TMSRV" / "Run" / "heightmap.dat", conflict);
	WriteBinary(legacy / "AttributeMap.dat",
		Pattern(content::kAttributeMapBytes, 5));

	content::ConvertResult converted;
	REQUIRE_FALSE(content::ConvertLegacy(legacy.string(), &converted));
	REQUIRE_FALSE(converted.snapshot.has_maps);

	bool reported = false;

	for (const content::RecordReport &report : converted.reports)
	{
		if (report.status == "rejected" && report.file == "heightmap.dat")
		{
			reported = true;
			REQUIRE(report.message.find("conflicts") != std::string::npos);
		}
	}

	REQUIRE(reported);
}
