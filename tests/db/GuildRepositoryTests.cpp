/*
 * Guild repository and legacy import integration tests.
 *
 * These cases need the throwaway PostgreSQL instance provided by
 * tests/db/run_db_tests.{ps1,sh}.
 */

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Basedef.h"
#include "DbTestSupport.h"
#include "storage/GuildRepository.h"
#include "storage/GuildStateImporter.h"
#include "storage/LegacyImporter.h"

namespace
{

namespace fs = std::filesystem;

storage::GuildZoneRecord Zone(int server, int zone, int charge, int tax,
	int money = 0)
{
	storage::GuildZoneRecord row;
	row.group_id = 0;
	row.server_id = server;
	row.zone_id = zone;
	row.charge_guild = charge;
	row.city_tax = tax;
	row.challenge_money = money;
	return row;
}

void ReadZones(storage::GuildZoneRecord zones[5], int server, int charge = 0,
	int tax = 10)
{
	for (int zone = 0; zone < 5; ++zone)
		zones[zone] = Zone(server, zone, zone == 0 ? charge : 0, tax);
}

struct LegacyTree
{
	fs::path root;

	LegacyTree()
	{
		static unsigned int counter = 0;
		root = fs::temp_directory_path()
			/ ("w2pp_guild_import_" + std::to_string(++counter));
		std::error_code error;
		fs::remove_all(root, error);
		fs::create_directories(root);
	}

	~LegacyTree()
	{
		std::error_code error;
		fs::remove_all(root, error);
	}

	void Write(const std::string &name, const std::string &text)
	{
		std::ofstream stream(root / name, std::ios::binary | std::ios::trunc);
		stream << text;
	}
};

} // namespace

TEST_CASE("guild repository creates and persists server defaults", "[db][guild]")
{
	TestDatabase test;
	storage::GuildRepository repository(test.Db());

	storage::GuildStateRecord state;
	storage::GuildZoneRecord zones[5];
	std::string error;

	REQUIRE(repository.EnsureServer(0, 3, &state, zones, &error));
	REQUIRE(state.server_id == 3);
	REQUIRE(state.guild_counter == 1);
	REQUIRE(state.revision == 0);
	REQUIRE(zones[0].city_tax == 10);
	REQUIRE(zones[4].city_tax == 10);
	REQUIRE(zones[0].charge_guild == 0);

	// A second call returns the same persisted rows rather than resetting them.
	state.guild_counter = 99;
	state.revision = 4;

	storage::GuildZoneRecord updated[5];
	ReadZones(updated, 3, 555, 15);

	long long stored = 0;
	REQUIRE(repository.SaveState(state, updated, &stored, &error)
		== storage::GuildStateSaveResult::Saved);

	storage::GuildStateRecord reloaded;
	storage::GuildZoneRecord reloadedZones[5];
	REQUIRE(repository.EnsureServer(0, 3, &reloaded, reloadedZones, &error));
	REQUIRE(reloaded.guild_counter == 99);
	REQUIRE(reloaded.revision == 4);
	REQUIRE(reloadedZones[0].charge_guild == 555);
	REQUIRE(reloadedZones[0].city_tax == 15);
}

TEST_CASE("guild repository isolates groups and servers", "[db][guild]")
{
	TestDatabase test;
	storage::GuildRepository repository(test.Db());

	std::string error;

	storage::GuildStateRecord state0;
	storage::GuildZoneRecord zones0[5];
	REQUIRE(repository.EnsureServer(0, 0, &state0, zones0, &error));

	storage::GuildStateRecord state1;
	storage::GuildZoneRecord zones1[5];
	REQUIRE(repository.EnsureServer(1, 0, &state1, zones1, &error));

	state0.revision = 1;
	state0.guild_counter = 11;
	ReadZones(zones0, 0, 111, 11);

	state1.revision = 1;
	state1.guild_counter = 22;
	ReadZones(zones1, 0, 222, 12);

	long long stored = 0;
	REQUIRE(repository.SaveState(state0, zones0, &stored, &error)
		== storage::GuildStateSaveResult::Saved);
	REQUIRE(repository.SaveState(state1, zones1, &stored, &error)
		== storage::GuildStateSaveResult::Saved);

	storage::GuildStateRecord state0b;
	storage::GuildZoneRecord zones0b[5];
	REQUIRE(repository.EnsureServer(0, 1, &state0b, zones0b, &error));

	state0b.revision = 1;
	state0b.guild_counter = 33;
	ReadZones(zones0b, 1, 333, 13);
	REQUIRE(repository.SaveState(state0b, zones0b, &stored, &error)
		== storage::GuildStateSaveResult::Saved);

	storage::GuildGroupState group0;
	storage::GuildGroupState group1;
	REQUIRE(repository.LoadGroup(0, &group0, &error));
	REQUIRE(repository.LoadGroup(1, &group1, &error));

	REQUIRE(group0.states.size() == 2);
	REQUIRE(group1.states.size() == 1);
	REQUIRE(group0.states[0].server_id == 0);
	REQUIRE(group0.states[0].guild_counter == 11);
	REQUIRE(group0.states[1].server_id == 1);
	REQUIRE(group0.states[1].guild_counter == 33);
	REQUIRE(group1.states[0].guild_counter == 22);
	REQUIRE(group0.zones[0].charge_guild == 111);
	REQUIRE(group0.zones[5].charge_guild == 333);
	REQUIRE(group1.zones[0].charge_guild == 222);
	REQUIRE(group0.zones[0].city_tax == 11);
	REQUIRE(group0.zones[5].city_tax == 13);
	REQUIRE(group1.zones[0].city_tax == 12);
}

TEST_CASE("guild repository ignores stale revisions", "[db][guild]")
{
	TestDatabase test;
	storage::GuildRepository repository(test.Db());

	std::string error;

	storage::GuildStateRecord state;
	storage::GuildZoneRecord zones[5];
	REQUIRE(repository.EnsureServer(0, 0, &state, zones, &error));

	state.revision = 7;
	state.guild_counter = 70;
	ReadZones(zones, 0, 700, 10);

	long long stored = 0;
	REQUIRE(repository.SaveState(state, zones, &stored, &error)
		== storage::GuildStateSaveResult::Saved);
	REQUIRE(stored == 7);

	storage::GuildZoneRecord staleZones[5];
	ReadZones(staleZones, 0, 999, 20);

	storage::GuildStateRecord stale = state;
	stale.revision = 6;
	stale.guild_counter = 60;

	REQUIRE(repository.SaveState(stale, staleZones, &stored, &error)
		== storage::GuildStateSaveResult::Stale);
	REQUIRE(stored == 7);

	storage::GuildGroupState group;
	REQUIRE(repository.LoadGroup(0, &group, &error));
	REQUIRE(group.states[0].revision == 7);
	REQUIRE(group.states[0].guild_counter == 70);
	REQUIRE(group.zones[0].charge_guild == 700);
	REQUIRE(group.zones[0].city_tax == 10);
}

TEST_CASE("guild names are stored byte-exactly", "[db][guild]")
{
	TestDatabase test;
	storage::GuildRepository repository(test.Db());

	std::string error;

	storage::GuildNameRecord name;
	name.group_id = 0;
	name.server_id = 2;
	name.guild_id = 2 * MAX_GUILD + 5;
	name.name = {0x41, 0x00, 0x42, 0xFF, 0x43};

	REQUIRE(repository.SaveName(name, &error));

	storage::GuildGroupState group;
	REQUIRE(repository.LoadGroup(0, &group, &error));

	bool found = false;

	for (const storage::GuildNameRecord &row : group.names)
	{
		if (row.server_id == 2 && row.guild_id == name.guild_id)
		{
			found = true;
			REQUIRE(row.name == name.name);
		}
	}

	REQUIRE(found);
}

TEST_CASE("guild tables reject invalid values", "[db][guild]")
{
	TestDatabase test;

	auto insertZone = [&test](int zone, int tax)
	{
		return test.Db().ExecParams(
			"INSERT INTO guild_zone (group_id, server_id, zone_id, city_tax) "
			"VALUES (0, 0, $1, $2)",
			{storage::ParamInt(zone), storage::ParamInt(tax)}, false);
	};

	CHECK_FALSE(insertZone(5, 10).Ok());
	CHECK_FALSE(insertZone(0, 21).Ok());

	storage::Result info = test.Db().ExecParams(
		"INSERT INTO guild_info (group_id, guild_id, fame) VALUES (0, $1, 1)",
		{storage::ParamInt(70000)}, false);
	CHECK_FALSE(info.Ok());

	storage::Result relation = test.Db().ExecParams(
		"INSERT INTO guild_relation (group_id, guild_id, kind, target_guild) "
		"VALUES (0, 1, 2, 3)", {}, false);
	CHECK_FALSE(relation.Ok());

	storage::Result first = test.Db().ExecParams(
		"INSERT INTO guild_state (group_id, server_id, guild_counter, revision) "
		"VALUES (0, 0, 1, 0)", {}, false);
	REQUIRE(first.Ok());

	storage::Result duplicate = test.Db().ExecParams(
		"INSERT INTO guild_state (group_id, server_id, guild_counter, revision) "
		"VALUES (0, 0, 2, 1)", {}, false);
	CHECK_FALSE(duplicate.Ok());
}

TEST_CASE("legacy guild import is complete, repeatable and refuses overwrite",
	"[db][guild]")
{
	TestDatabase test;
	storage::GuildRepository repository(test.Db());
	storage::GuildStateImporter importer(repository);

	LegacyTree tree;
	tree.Write("Guild_00_01.txt",
		"42 1234 0 0 0 0 0 0 0 0 0 7 10 10 10 10 0 0 0 0 0 0 0 0 0 0");
	tree.Write("Chall_00_01.txt", "10 20 30 40 50\n");
	tree.Write("Trans.txt", "1\n40960 2 4321\n");

	storage::ImportOptions options;
	options.guild_state = tree.root.string();

	options.dry_run = true;
	storage::ImportReport dry = importer.Run(options, nullptr);
	REQUIRE(dry.success);

	bool any = true;
	std::string error;
	REQUIRE(repository.AnyRows(0, &any, &error));
	REQUIRE_FALSE(any);

	options.dry_run = false;

	storage::ImportReport report = importer.Run(options, nullptr);
	REQUIRE(report.success);

	storage::GuildGroupState group;
	REQUIRE(repository.LoadGroup(0, &group, &error));
	REQUIRE(group.states.size() == 1);
	REQUIRE(group.states[0].guild_counter == 42);
	REQUIRE(group.zones.size() == 5);
	REQUIRE(group.zones[0].charge_guild == 1234);
	REQUIRE(group.zones[0].city_tax == 7);
	REQUIRE(group.zones[0].challenge_money == 10);
	REQUIRE(group.zones[4].challenge_money == 50);
	REQUIRE(group.transfers.size() == 1);
	REQUIRE(group.transfers[0].source_conn == 2);
	REQUIRE(group.transfers[0].source_guild == 4321);

	// A second run without replacement reports the existing rows.
	storage::ImportReport second = importer.Run(options, nullptr);
	REQUIRE_FALSE(second.success);

	bool refused = false;

	for (const std::string &line : second.lines)
	{
		if (line.find("already exist") != std::string::npos)
			refused = true;
	}

	REQUIRE(refused);

	options.replace = true;
	storage::ImportReport replaced = importer.Run(options, nullptr);
	REQUIRE(replaced.success);

	REQUIRE(repository.LoadGroup(0, &group, &error));
	REQUIRE(group.states.size() == 1);
	REQUIRE(group.zones.size() == 5);
}

TEST_CASE("guild info, relations and transfers round-trip", "[db][guild]")
{
	TestDatabase test;
	storage::GuildRepository repository(test.Db());

	std::string error;

	storage::GuildInfoRecord info;
	info.group_id = 0;
	info.guild_id = 2 * MAX_GUILD + 7;
	info.fame = 123;
	info.clan = 4;
	info.citizen = 2;
	REQUIRE(repository.SaveInfo(info, &error));

	storage::GuildRelationRecord war;
	war.group_id = 0;
	war.guild_id = info.guild_id;
	war.kind = storage::GuildRelationWar;
	war.target_guild = 2 * MAX_GUILD + 8;
	REQUIRE(repository.SaveRelation(war, &error));

	storage::GuildRelationRecord ally = war;
	ally.kind = storage::GuildRelationAlly;
	ally.target_guild = 2 * MAX_GUILD + 9;
	REQUIRE(repository.SaveRelation(ally, &error));

	storage::GuildTransferRecord transfer;
	transfer.group_id = 0;
	transfer.sequence = 3;
	transfer.source_conn = 2;
	transfer.source_guild = 4321;
	REQUIRE(repository.SaveTransfer(transfer, &error));

	storage::GuildGroupState group;
	REQUIRE(repository.LoadGroup(0, &group, &error));

	REQUIRE(group.info.size() == 1);
	REQUIRE(group.info[0].fame == 123);
	REQUIRE(group.info[0].clan == 4);
	REQUIRE(group.info[0].citizen == 2);
	REQUIRE(group.relations.size() == 2);
	REQUIRE(group.transfers.size() == 1);
	REQUIRE(group.transfers[0].sequence == 3);
	REQUIRE(group.transfers[0].source_guild == 4321);
}

TEST_CASE("guild state survives a database reconnect", "[db][guild]")
{
	TestDatabase test;

	{
		storage::GuildRepository repository(test.Db());

		storage::GuildStateRecord state;
		storage::GuildZoneRecord zones[5];
		std::string error;
		REQUIRE(repository.EnsureServer(0, 4, &state, zones, &error));

		state.revision = 3;
		state.guild_counter = 77;
		ReadZones(zones, 4, 900, 13);
		zones[2].challenge_guild = 901;
		zones[2].challenge_money = 1500;

		long long stored = 0;
		REQUIRE(repository.SaveState(state, zones, &stored, &error)
			== storage::GuildStateSaveResult::Saved);
	}

	storage::Database second;
	std::string error;
	REQUIRE(second.Connect(test.Config(), &error));

	storage::GuildRepository reopened(second);
	storage::GuildStateRecord state;
	storage::GuildZoneRecord zones[5];
	REQUIRE(reopened.EnsureServer(0, 4, &state, zones, &error));
	REQUIRE(state.guild_counter == 77);
	REQUIRE(state.revision == 3);
	REQUIRE(zones[0].charge_guild == 900);
	REQUIRE(zones[0].city_tax == 13);
	REQUIRE(zones[2].challenge_guild == 901);
	REQUIRE(zones[2].challenge_money == 1500);

	second.Close();
}
