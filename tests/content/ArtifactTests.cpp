/*
 * Client artifact generation: golden format, checksum, salt and merged view.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "Basedef.h"
#include "content/ClientArtifacts.h"
#include "content/ClientSalts.h"
#include "content/Convert.h"
#include "content/LegacyApply.h"

namespace
{

struct TempDir
{
	TempDir()
	{
		static int counter = 0;
		path = std::filesystem::temp_directory_path()
			/ ("w2pp_artifact_" + std::to_string(++counter) + "_"
				+ std::to_string(std::hash<std::string>()(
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

class ScopedWorkingDirectory
{
public:
	explicit ScopedWorkingDirectory(const std::filesystem::path &path)
		: original(std::filesystem::current_path())
	{
		std::filesystem::current_path(path);
	}

	~ScopedWorkingDirectory()
	{
		std::error_code code;
		std::filesystem::current_path(original, code);
	}

private:
	std::filesystem::path original;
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

void WriteFile(const std::filesystem::path &path, const std::string &bytes)
{
	std::ofstream stream(path, std::ios::binary | std::ios::trunc);
	stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::string Deobfuscated(std::string bytes, unsigned char key)
{
	for (char &character : bytes)
		character = static_cast<char>(character ^ key);

	return bytes;
}

// Independent copy of the legacy 9-period checksum. It deliberately uses
// signed char the way the 32-bit server did.
int ReferenceSum2(const std::string &bytes)
{
	long long sum = 0;

	for (std::size_t i = 0; i < bytes.size(); ++i)
	{
		const int value = static_cast<signed char>(bytes[i]);
		const int mod = static_cast<int>(i % 9);

		if (mod == 0)
			sum += value * 2;

		if (mod == 1)
			sum += (value ^ 0xFF);

		if (mod == 2)
			sum += value / 3;

		if (mod == 3)
			sum += value * 2;

		if (mod == 4)
			sum -= (value ^ 0x5A);

		if (mod == 5)
			sum -= value;
		else
			sum += value / 5;
	}

	return static_cast<int>(sum);
}

content::Snapshot ArtifactSnapshot()
{
	content::Snapshot snapshot;
	snapshot.has_items = true;
	snapshot.has_skills = true;

	content::ItemEntry item;
	item.index = 400;
	item.name = "Sword";
	item.mesh = 3;
	item.texture = 4;
	item.req = { 5, 6, 7, 8, 9 };
	item.effects[0] = { 2, 11 };
	item.price = 150;
	item.unique = 1;
	item.pos = 2;
	item.extra = 3;
	item.grade = 4;
	snapshot.items.push_back(item);

	content::SkillEntry skill;
	skill.index = 7;
	skill.skill_point = 12;
	skill.mana = 13;
	skill.range = 14;
	skill.action = { 1, 2, 3, 4, 5, 6 };
	snapshot.skills.push_back(skill);

	snapshot.has_messages = true;
	content::MessageEntry message;
	message.id = 0;
	message.text = "Hello";
	snapshot.messages.push_back(message);
	message.id = 5;
	message.text = "World";
	snapshot.messages.push_back(message);

	snapshot.has_init_items = true;
	content::InitItemEntry initItem;
	initItem.ordinal = 0;
	initItem.index = 100;
	initItem.x = 10;
	initItem.y = 20;
	initItem.rotate = 1;
	snapshot.init_items.push_back(initItem);
	initItem.ordinal = 1;
	initItem.index = 101;
	initItem.x = 11;
	initItem.y = 21;
	initItem.rotate = 2;
	snapshot.init_items.push_back(initItem);
	return snapshot;
}

} // namespace

TEST_CASE("client artifacts reproduce the legacy checksum and salt",
	"[content][artifacts]")
{
	TempDir out;
	const content::Snapshot snapshot = ArtifactSnapshot();
	content::ClientSalts salts;
	salts.item = 0x11223344;
	salts.item_present = true;
	salts.skill = -7;
	salts.skill_present = true;

	std::string error;
	REQUIRE(content::WriteClientArtifacts(snapshot, salts, out.path.string(),
		&error));

	REQUIRE(std::filesystem::exists(out.path / "ItemList.bin"));
	REQUIRE(std::filesystem::exists(out.path / "SkillData.bin"));
	REQUIRE(std::filesystem::exists(out.path / "ItemCSum.h"));
	REQUIRE(std::filesystem::exists(out.path / "SkillCSum.h"));

	const std::string items = ReadFile(out.path / "ItemList.bin");
	const std::size_t itemSize
		= sizeof(STRUCT_ITEMLIST) * MAX_ITEMLIST;
	REQUIRE(items.size() == itemSize + sizeof(std::int32_t));

	std::int32_t salt = 0;
	std::memcpy(&salt, items.data() + itemSize, sizeof(salt));
	REQUIRE(salt == 0x11223344);

	std::string plain = items.substr(0, itemSize);

	for (char &character : plain)
		character = static_cast<char>(character ^ 0x5A);

	const std::string itemHeader = ReadFile(out.path / "ItemCSum.h");
	REQUIRE(itemHeader == "#define ITEM_CHECKSUM "
		+ std::to_string(ReferenceSum2(items.substr(0, itemSize))) + "\n");

	const std::string skills = ReadFile(out.path / "SkillData.bin");
	const std::size_t skillSize = sizeof(STRUCT_SPELL) * MAX_SKILLINDEX;
	REQUIRE(skills.size() == skillSize + sizeof(std::int32_t));

	std::int32_t skillSalt = 0;
	std::memcpy(&skillSalt, skills.data() + skillSize, sizeof(skillSalt));
	REQUIRE(skillSalt == -7);

	REQUIRE(ReadFile(out.path / "SkillCSum.h") == "#define SKILL_CHECKSUM "
		+ std::to_string(ReferenceSum2(skills.substr(0, skillSize))));
}

TEST_CASE("client message and initial-item artifacts use the legacy layout",
	"[content][artifacts]")
{
	TempDir out;
	const content::Snapshot snapshot = ArtifactSnapshot();
	content::ClientSalts salts;
	std::string error;
	REQUIRE(content::WriteClientArtifacts(snapshot, salts, out.path.string(),
		&error));

	const std::size_t messageSize
		= static_cast<std::size_t>(MAX_STRING) * 128;
	const std::string messages = ReadFile(out.path / "UI" / "strdef.bin");
	REQUIRE(messages.size() == messageSize + sizeof(int));

	const std::string plainMessages
		= Deobfuscated(messages.substr(0, messageSize), 0x5A);
	REQUIRE(std::string(plainMessages.data()) == "Hello");
	REQUIRE(std::string(plainMessages.data() + 5 * 128) == "World");

	const std::size_t initItemSize
		= sizeof(STRUCT_INITITEM) * MAX_INITITEM;
	const std::string initItems = ReadFile(out.path / "InitItem.bin");
	REQUIRE(initItems.size() == initItemSize);

	const std::string plainInitItems = Deobfuscated(initItems, 0xFF);
	STRUCT_INITITEM initItem;
	std::memcpy(&initItem, plainInitItems.data(), sizeof(initItem));
	REQUIRE(initItem.PosX == 10);
	REQUIRE(initItem.PosY == 20);
	REQUIRE(initItem.ItemIndex == 100);
	REQUIRE(initItem.Rotate == 1);

	std::memcpy(&initItem, plainInitItems.data() + sizeof(initItem),
		sizeof(initItem));
	REQUIRE(initItem.PosX == 11);
	REQUIRE(initItem.PosY == 21);
	REQUIRE(initItem.ItemIndex == 101);
	REQUIRE(initItem.Rotate == 2);
}

TEST_CASE("client message and initial-item artifacts match the legacy writers",
	"[content][artifacts][convert]")
{
	const std::string fixture
		= std::string(W2PP_SOURCE_DIR) + "/tests/fixtures/content/legacy";
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(fixture, &result));

	TempDir generated;
	content::ClientSalts salts;
	std::string error;
	REQUIRE(content::WriteClientArtifacts(result.snapshot, salts,
		generated.path.string(), &error));

	TempDir legacy;
	const std::filesystem::path runDir = legacy.path / "run" / "bin";
	std::filesystem::create_directories(runDir / "UI");
	std::filesystem::create_directories(legacy.path / "Common");

	{
		ScopedWorkingDirectory cwd(runDir);
		REQUIRE(content::ApplyShared(result.snapshot, &error));
		BASE_WriteMessageBin();
		BASE_WriteInitItem();
	}

	REQUIRE(ReadFile(generated.path / "UI" / "strdef.bin")
		== ReadFile(runDir / "UI" / "strdef.bin"));
	REQUIRE(ReadFile(generated.path / "InitItem.bin")
		== ReadFile(legacy.path / "Common" / "InitItem.bin"));
}

TEST_CASE("a deliberate value change changes the artifact checksum",
	"[content][artifacts]")
{
	TempDir first;
	TempDir second;
	content::Snapshot snapshot = ArtifactSnapshot();
	content::ClientSalts salts;
	std::string error;

	REQUIRE(content::WriteClientArtifacts(snapshot, salts, first.path.string(),
		&error));
	snapshot.items[0].price = 151;
	REQUIRE(content::WriteClientArtifacts(snapshot, salts, second.path.string(),
		&error));

	REQUIRE(ReadFile(first.path / "ItemCSum.h")
		!= ReadFile(second.path / "ItemCSum.h"));
}

TEST_CASE("the client item view contains the extra-item override",
	"[content][artifacts][convert]")
{
	const std::string fixture
		= std::string(W2PP_SOURCE_DIR) + "/tests/fixtures/content/legacy";
	content::ConvertResult result;
	REQUIRE(content::ConvertLegacy(fixture, &result));

	TempDir out;
	content::ClientSalts salts;
	std::string error;
	REQUIRE(content::WriteClientArtifacts(result.snapshot, salts,
		out.path.string(), &error));

	const std::string bytes = ReadFile(out.path / "ItemList.bin");
	const std::size_t itemSize
		= sizeof(STRUCT_ITEMLIST) * MAX_ITEMLIST;
	REQUIRE(bytes.size() > itemSize);

	std::string plain = bytes.substr(0, itemSize);

	for (char &character : plain)
		character = static_cast<char>(character ^ 0x5A);

	STRUCT_ITEMLIST item;
	std::memcpy(&item, plain.data() + sizeof(STRUCT_ITEMLIST) * 101,
		sizeof(item));
	REQUIRE(std::string(item.Name) == "DaggerPlus");

	// Skill items use mesh -1 and put the SkillData.csv index in the texture
	// slot; item 5026 is the Flash skill at index 26.
	std::memcpy(&item, plain.data() + sizeof(STRUCT_ITEMLIST) * 5026,
		sizeof(item));
	REQUIRE(std::string(item.Name) == "Flash");
	REQUIRE(item.IndexMesh == -1);
	REQUIRE(item.IndexTexture == 26);
}

TEST_CASE("client salts are captured, written and loaded", "[content][salts]")
{
	TempDir source;
	TempDir pack;

	std::int32_t itemSalt = 1234;
	std::int32_t skillSalt = -5678;
	std::string itemBytes(sizeof(STRUCT_ITEMLIST), '\0');
	itemBytes.append(reinterpret_cast<const char *>(&itemSalt),
		sizeof(itemSalt));
	WriteFile(source.path / "ItemList.bin", itemBytes);

	std::string skillBytes(sizeof(STRUCT_SPELL), '\0');
	skillBytes.append(reinterpret_cast<const char *>(&skillSalt),
		sizeof(skillSalt));
	WriteFile(source.path / "SkillData.bin", skillBytes);

	const content::ClientSalts captured
		= content::CaptureClientSalts(source.path.string());
	REQUIRE(captured.item_present);
	REQUIRE(captured.item == itemSalt);
	REQUIRE(captured.skill_present);
	REQUIRE(captured.skill == skillSalt);

	std::string error;
	REQUIRE(content::WriteClientSalts(pack.path.string(), captured, false,
		&error));
	REQUIRE_FALSE(content::WriteClientSalts(pack.path.string(), captured, false,
		&error));

	content::ClientSalts loaded;
	REQUIRE(content::LoadClientSalts(pack.path.string(), &loaded, &error));
	REQUIRE(loaded.item_present);
	REQUIRE(loaded.item == itemSalt);
	REQUIRE(loaded.skill_present);
	REQUIRE(loaded.skill == skillSalt);
}
