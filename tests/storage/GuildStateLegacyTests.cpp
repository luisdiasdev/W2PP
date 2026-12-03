/*
 * Legacy guild-state parser tests. No PostgreSQL is required.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Basedef.h"
#include "storage/GuildStateLegacy.h"

namespace
{

namespace fs = std::filesystem;

struct TempGuildTree
{
	fs::path root;

	TempGuildTree()
	{
		static unsigned int counter = 0;
		root = fs::temp_directory_path()
			/ ("w2pp_guild_legacy_" + std::to_string(++counter));
		std::error_code error;
		fs::remove_all(root, error);
		fs::create_directories(root);
	}

	~TempGuildTree()
	{
		std::error_code error;
		fs::remove_all(root, error);
	}

	void WriteText(const std::string &name, const std::string &text)
	{
		std::ofstream stream(root / name, std::ios::binary | std::ios::trunc);
		stream << text;
	}

	void WriteGuildInfo(const std::vector<STRUCT_GUILDINFO> &rows)
	{
		std::vector<unsigned char> bytes(65536 * sizeof(STRUCT_GUILDINFO), 0);

		for (std::size_t i = 0; i < rows.size(); ++i)
			std::memcpy(bytes.data() + i * sizeof(STRUCT_GUILDINFO),
				&rows[i], sizeof(STRUCT_GUILDINFO));

		std::ofstream stream(root / "GuildInfo", std::ios::binary | std::ios::trunc);
		stream.write(reinterpret_cast<const char *>(bytes.data()),
			static_cast<std::streamsize>(bytes.size()));
	}
};

std::string GuildFile(int counter, int charge = 0, int tax = 10)
{
	std::string text = std::to_string(counter);

	for (int zone = 0; zone < 5; ++zone)
		text += " " + std::to_string(zone == 0 ? charge : 0);

	for (int zone = 0; zone < 5; ++zone)
		text += " 0";

	for (int zone = 0; zone < 5; ++zone)
		text += " " + std::to_string(tax);

	for (int zone = 0; zone < 5; ++zone)
		text += " 0";

	for (int zone = 0; zone < 5; ++zone)
		text += " 0";

	return text;
}

} // namespace

TEST_CASE("legacy guild tree maps counters, zones and transfers", "[storage][guild]")
{
	TempGuildTree tree;
	tree.WriteText("Guild_00_03.txt", GuildFile(42, 1234, 7));
	tree.WriteText("Chall_00_03.txt", "10 20 30 40 50\n");
	tree.WriteText("Trans.txt", "1\n40960 2 4321\n");

	std::vector<STRUCT_GUILDINFO> info(4);
	info[2].Fame = 55;
	info[2].Clan = 2;
	info[2].Citizen = 1;
	tree.WriteGuildInfo(info);

	storage::LegacyGuildTree parsed;
	std::string error;

	REQUIRE(storage::LoadLegacyGuildTree(tree.root.string(), &parsed, &error));
	CAPTURE(parsed.rejected);

	REQUIRE(parsed.success);
	REQUIRE(parsed.rejected == 0);
	REQUIRE(parsed.servers.size() == 1);
	REQUIRE(parsed.servers[0].group == 0);
	REQUIRE(parsed.servers[0].server == 3);
	REQUIRE(parsed.servers[0].guild_counter == 42);
	REQUIRE(parsed.servers[0].zones[0].charge_guild == 1234);
	REQUIRE(parsed.servers[0].zones[0].city_tax == 7);
	REQUIRE(parsed.servers[0].zones[4].challenge_money == 50);
	REQUIRE(parsed.info.size() == 1);
	REQUIRE(parsed.info[0].guild == 2);
	REQUIRE(parsed.info[0].fame == 55);
	REQUIRE(parsed.info[0].clan == 2);
	REQUIRE(parsed.info[0].citizen == 1);
	REQUIRE(parsed.transfers.size() == 1);
	REQUIRE(parsed.transfers[0].sequence == 0);
	REQUIRE(parsed.transfers[0].source_conn == 2);
	REQUIRE(parsed.transfers[0].source_guild == 4321);
}

TEST_CASE("legacy guild tree reports missing optional files as defaulted", "[storage][guild]")
{
	TempGuildTree tree;
	tree.WriteText("Guild_01_00.txt", GuildFile(5));

	storage::LegacyGuildTree parsed;
	std::string error;

	REQUIRE(storage::LoadLegacyGuildTree(tree.root.string(), &parsed, &error));
	REQUIRE(parsed.success);
	REQUIRE(parsed.defaulted >= 2);
	REQUIRE(parsed.has_guild_info_file == false);
	REQUIRE(parsed.has_transfer_file == false);
	REQUIRE(parsed.servers.size() == 1);
	REQUIRE(parsed.servers[0].zones[0].challenge_money == 0);
}

TEST_CASE("legacy guild tree rejects out-of-range zone values", "[storage][guild]")
{
	TempGuildTree tree;
	tree.WriteText("Guild_00_00.txt", GuildFile(1, 0, 99));

	storage::LegacyGuildTree parsed;
	std::string error;

	REQUIRE(storage::LoadLegacyGuildTree(tree.root.string(), &parsed, &error));
	REQUIRE_FALSE(parsed.success);
	REQUIRE(parsed.rejected > 0);

	bool found = false;

	for (const std::string &line : parsed.lines)
	{
		if (line.find("Guild_00_00.txt") != std::string::npos
			&& line.find("99") != std::string::npos)
			found = true;
	}

	REQUIRE(found);
}

TEST_CASE("legacy guild tree rejects malformed records", "[storage][guild]")
{
	TempGuildTree tree;
	tree.WriteText("Guild_00_00.txt", "1 2 three");

	storage::LegacyGuildTree parsed;
	std::string error;

	REQUIRE(storage::LoadLegacyGuildTree(tree.root.string(), &parsed, &error));
	REQUIRE_FALSE(parsed.success);

	bool found = false;

	for (const std::string &line : parsed.lines)
	{
		if (line.find("Guild_00_00.txt") != std::string::npos
			&& line.find("invalid integer") != std::string::npos)
			found = true;
	}

	REQUIRE(found);
}

TEST_CASE("legacy guild tree parses the same input deterministically", "[storage][guild]")
{
	TempGuildTree tree;
	tree.WriteText("Guild_00_01.txt", GuildFile(9, 77, 3));
	tree.WriteText("Chall_00_01.txt", "1 2 3 4 5\n");

	storage::LegacyGuildTree first;
	storage::LegacyGuildTree second;
	std::string error;

	REQUIRE(storage::LoadLegacyGuildTree(tree.root.string(), &first, &error));
	REQUIRE(storage::LoadLegacyGuildTree(tree.root.string(), &second, &error));

	REQUIRE(first.success);
	REQUIRE(second.success);
	REQUIRE(first.lines == second.lines);
	REQUIRE(first.servers.size() == second.servers.size());
	REQUIRE(first.servers[0].guild_counter == second.servers[0].guild_counter);
	REQUIRE(first.servers[0].zones[0].charge_guild
		== second.servers[0].zones[0].charge_guild);
}
