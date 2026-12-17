/*
 * Settings model, schema and loader tests.
 */

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "config/RuntimeSettings.h"
#include "config/Settings.h"
#include "platform/Path.h"

namespace
{

const char *const kValidDocument = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"
)";

std::string ReadFile(const std::filesystem::path &path)
{
	std::ifstream stream(path, std::ios::binary);
	std::ostringstream buffer;
	buffer << stream.rdbuf();
	return buffer.str();
}

config::LoadResult LoadAs(const std::string &text, config::ProcessKind kind,
	const config::Environment &env = config::Environment())
{
	return config::LoadText(text, "settings.toml", env, kind);
}

config::Settings SampleSettings()
{
	config::Settings settings;

	config::ServerGroup group;
	group.address = "127.0.0.1";
	group.game_servers.push_back("127.0.0.1");
	settings.server_list.groups.push_back(group);

	settings.dbsrv.host = "db.example";
	settings.dbsrv.port = 6543;
	settings.dbsrv.database = "w2pp_test";
	settings.dbsrv.user = "tester";
	settings.dbsrv.sslmode = "require";
	settings.dbsrv.bcrypt_cost = 11;
	settings.dbsrv.auth_max_failures = 7;
	settings.dbsrv.auth_lockout_seconds = 120;
	settings.dbsrv.admin_ips = { "127.0.0.1", "10.0.0.5" };
	settings.dbsrv.redirect.enabled = false;

	settings.tmsrv.local_ip = "127.0.0.1";
	settings.tmsrv.billing.enabled = false;
	settings.tmsrv.game.party_bonus = 125;
	settings.tmsrv.game.potion_delay = 700;
	settings.tmsrv.game.ev_on = 1;
	settings.tmsrv.game.ev_index = 42;
	settings.tmsrv.game.drop_bonus[3] = 555;

	settings.tmsrv.game.treasure[0].source = 100;
	settings.tmsrv.game.treasure[0].index[0] = 11;
	settings.tmsrv.game.treasure[0].rates[4] = 9;

	config::MacBlockEntry blocked;
	blocked.address = {1, 2, 3, 4};
	settings.tmsrv.security.mac_block.push_back(blocked);

	blocked.address = {255, 16, 0, 7};
	settings.tmsrv.security.mac_block.push_back(blocked);

	return settings;
}

std::string AdminDocument(const std::string &adminIps)
{
	return std::string("config_version = 1\n")
		+ "[[server_list.groups]]\n"
		+ "address = \"127.0.0.1\"\n"
		+ "game_servers = [\"127.0.0.1\"]\n\n"
		+ "[dbsrv]\n"
		+ "admin_ips = " + adminIps + "\n\n"
		+ "[tmsrv]\n"
		+ "local_ip = \"127.0.0.1\"\n";
}

std::vector<std::string> DocumentedKeys()
{
	return
	{
		"config_version",
		"server_list",
		"server_list.groups",
		"server_list.groups[].address",
		"server_list.groups[].game_servers",
		"content",
		"content.root",
		"content.manifest",
		"content.verify_hashes",
		"logs",
		"logs.keep_days",
		"logs.max_file_mb",
		"dbsrv",
		"dbsrv.host",
		"dbsrv.port",
		"dbsrv.database",
		"dbsrv.user",
		"dbsrv.sslmode",
		"dbsrv.bcrypt_cost",
		"dbsrv.auth_max_failures",
		"dbsrv.auth_lockout_seconds",
		"dbsrv.connect_timeout_seconds",
		"dbsrv.statement_timeout_ms",
		"dbsrv.lock_timeout_ms",
		"dbsrv.admin_ips",
		"dbsrv.redirect",
		"dbsrv.redirect.enabled",
		"dbsrv.redirect.host",
		"dbsrv.redirect.port",
		"dbsrv.redirect.client_id",
		"tmsrv",
		"tmsrv.local_ip",
		"tmsrv.billing",
		"tmsrv.billing.enabled",
		"tmsrv.billing.host",
		"tmsrv.billing.port",
		"tmsrv.game",
		"tmsrv.game.ev_index",
		"tmsrv.game.ev_delete",
		"tmsrv.game.ev_on",
		"tmsrv.game.ev_item",
		"tmsrv.game.ev_rate",
		"tmsrv.game.ev_start_index",
		"tmsrv.game.ev_current_index",
		"tmsrv.game.ev_end_index",
		"tmsrv.game.ev_notice",
		"tmsrv.game.double_mode",
		"tmsrv.game.dead_point",
		"tmsrv.game.dungeon_event",
		"tmsrv.game.stat_sapphire",
		"tmsrv.game.battle_royal_item",
		"tmsrv.game.bill_mode",
		"tmsrv.game.free_exp",
		"tmsrv.game.charsel_bill",
		"tmsrv.game.potion_count",
		"tmsrv.game.party_bonus",
		"tmsrv.game.guild_board",
		"tmsrv.game.drop_bonus",
		"tmsrv.game.party_dif",
		"tmsrv.game.kefra_status",
		"tmsrv.game.g_torre_hour",
		"tmsrv.game.rvr_hour",
		"tmsrv.game.drop_item",
		"tmsrv.game.br_hour",
		"tmsrv.game.max_nightmare",
		"tmsrv.game.potion_delay",
		"tmsrv.game.treasure",
		"tmsrv.game.treasure[].source",
		"tmsrv.game.treasure[].index",
		"tmsrv.game.treasure[].effect1",
		"tmsrv.game.treasure[].value1",
		"tmsrv.game.treasure[].effect2",
		"tmsrv.game.treasure[].value2",
		"tmsrv.game.treasure[].rates",
		"tmsrv.security",
		"tmsrv.security.mac_block",
		"tmsrv.security.mac_block[].address",
	};
}

} // namespace

TEST_CASE("settings round-trip parse", "[settings][config]")
{
	const std::string text = config::Serialize(SampleSettings());
	const config::LoadResult result = LoadAs(text, config::ProcessKind::GameServer);

	INFO(result.error);
	REQUIRE(result.ok);

	const config::Settings &settings = result.settings;

	REQUIRE(settings.config_version == config::kConfigVersion);
	REQUIRE(settings.server_list.groups.size() == 1);
	REQUIRE(settings.server_list.groups[0].address == "127.0.0.1");
	REQUIRE(settings.server_list.groups[0].game_servers.size() == 1);

	REQUIRE(settings.dbsrv.host == "db.example");
	REQUIRE(settings.dbsrv.port == 6543);
	REQUIRE(settings.dbsrv.database == "w2pp_test");
	REQUIRE(settings.dbsrv.sslmode == "require");
	REQUIRE(settings.dbsrv.bcrypt_cost == 11);
	REQUIRE(settings.dbsrv.auth_max_failures == 7);
	REQUIRE(settings.dbsrv.auth_lockout_seconds == 120);
	REQUIRE(settings.dbsrv.admin_ips.size() == 2);
	REQUIRE(settings.dbsrv.admin_ips[0] == "127.0.0.1");
	REQUIRE(settings.dbsrv.admin_ips[1] == "10.0.0.5");

	REQUIRE(settings.tmsrv.local_ip == "127.0.0.1");
	REQUIRE(settings.tmsrv.game.party_bonus == 125);
	REQUIRE(settings.tmsrv.game.potion_delay == 700);
	REQUIRE(settings.tmsrv.game.ev_on == 1);
	REQUIRE(settings.tmsrv.game.ev_index == 42);
	REQUIRE(settings.tmsrv.game.drop_bonus[3] == 555);
	REQUIRE(settings.tmsrv.game.treasure[0].source == 100);
	REQUIRE(settings.tmsrv.game.treasure[0].index[0] == 11);
	REQUIRE(settings.tmsrv.game.treasure[0].rates[4] == 9);
	REQUIRE(settings.tmsrv.security.mac_block.size() == 2);
	REQUIRE(settings.tmsrv.security.mac_block[0].address
		== std::array<std::int32_t, 4>{1, 2, 3, 4});
	REQUIRE(settings.tmsrv.security.mac_block[1].address
		== std::array<std::int32_t, 4>{255, 16, 0, 7});
}

TEST_CASE("settings key table is unique and covers the documented keys",
	"[settings][schema]")
{
	std::size_t count = 0;
	const config::KeySpec *keys = config::SettingsKeys(&count);

	REQUIRE(keys != nullptr);
	REQUIRE(count > 0);

	std::set<std::string> paths;

	for (std::size_t i = 0; i < count; ++i)
	{
		REQUIRE(keys[i].path != nullptr);
		const auto inserted = paths.insert(keys[i].path);
		INFO("duplicate path: " << keys[i].path);
		REQUIRE(inserted.second);
	}

	const std::vector<std::string> documented = DocumentedKeys();

	for (const std::string &path : documented)
	{
		INFO("missing documented key: " << path);
		REQUIRE(paths.count(path) == 1);
	}

	REQUIRE(paths.size() == documented.size());
}

TEST_CASE("settings defaults match the legacy server defaults",
	"[settings][defaults]")
{
	const config::LoadResult result = LoadAs(kValidDocument,
		config::ProcessKind::GameServer);

	INFO(result.error);
	REQUIRE(result.ok);

	const config::Settings &settings = result.settings;

	REQUIRE(settings.dbsrv.port == 5432);
	REQUIRE(settings.dbsrv.database == "w2pp");
	REQUIRE(settings.dbsrv.user == "w2pp");
	REQUIRE(settings.dbsrv.sslmode == "prefer");
	REQUIRE(settings.dbsrv.bcrypt_cost == 12);
	REQUIRE(settings.dbsrv.auth_max_failures == 5);
	REQUIRE(settings.dbsrv.auth_lockout_seconds == 900);
	REQUIRE(settings.dbsrv.connect_timeout_seconds == 10);
	REQUIRE(settings.dbsrv.statement_timeout_ms == 5000);
	REQUIRE(settings.dbsrv.lock_timeout_ms == 2000);
	REQUIRE(settings.dbsrv.admin_ips.empty());
	REQUIRE_FALSE(settings.dbsrv.redirect.enabled);

	REQUIRE(settings.tmsrv.game.ev_notice == 1);
	REQUIRE(settings.tmsrv.game.dead_point == 1);
	REQUIRE(settings.tmsrv.game.dungeon_event == 1);
	REQUIRE(settings.tmsrv.game.stat_sapphire == 30);
	REQUIRE(settings.tmsrv.game.bill_mode == 3);
	REQUIRE(settings.tmsrv.game.free_exp == 35);
	REQUIRE(settings.tmsrv.game.party_bonus == 100);
	REQUIRE(settings.tmsrv.game.party_dif == 150);
	REQUIRE(settings.tmsrv.game.g_torre_hour == 22);
	REQUIRE(settings.tmsrv.game.rvr_hour == 22);
	REQUIRE(settings.tmsrv.game.br_hour == 19);
	REQUIRE(settings.tmsrv.game.max_nightmare == 3);
	REQUIRE(settings.tmsrv.game.potion_delay == 500);

	for (int value : settings.tmsrv.game.drop_bonus)
		REQUIRE(value == 100);
}

TEST_CASE("settings rejects an out-of-range value with its accepted range",
	"[settings][validation]")
{
	std::string text = kValidDocument;
	text += "\n[tmsrv.game]\nparty_bonus = 999\n";

	const config::LoadResult result = LoadAs(text,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("party_bonus") != std::string::npos);
	REQUIRE(result.error.find("50-200") != std::string::npos);
}

TEST_CASE("settings rejects an unknown key by name", "[settings][validation]")
{
	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
pgport = 7000

[tmsrv]
local_ip = "127.0.0.1"
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("unknown key") != std::string::npos);
	REQUIRE(result.error.find("dbsrv.pgport") != std::string::npos);
}

TEST_CASE("settings rejects a missing required section", "[settings][validation]")
{
	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("missing required section [dbsrv]")
		!= std::string::npos);

	const config::LoadResult game = LoadAs(document,
		config::ProcessKind::GameServer);

	INFO(game.error);
	REQUIRE(game.ok);
}

TEST_CASE("settings rejects a document version the binary does not support",
	"[settings][validation]")
{
	std::string text = kValidDocument;
	text.replace(0, std::string("config_version = 1").size(),
		"config_version = 2");

	const config::LoadResult result = LoadAs(text,
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("config_version") != std::string::npos);
	REQUIRE(result.error.find("upgrade the binary") != std::string::npos);
}

TEST_CASE("settings rejects a malformed treasure entry", "[settings][validation]")
{
	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[tmsrv.game]
[[tmsrv.game.treasure]]
source = 1
index = [1, 2, 3]
effect1 = [0, 0, 0, 0, 0]
value1 = [0, 0, 0, 0, 0]
effect2 = [0, 0, 0, 0, 0]
value2 = [0, 0, 0, 0, 0]
rates = [1, 2, 3, 4, 5]
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("tmsrv.game.treasure[0].index")
		!= std::string::npos);
}

TEST_CASE("settings accepts the MAC block list and defaults to empty",
	"[settings][security]")
{
	const config::LoadResult empty = LoadAs(kValidDocument,
		config::ProcessKind::GameServer);

	INFO(empty.error);
	REQUIRE(empty.ok);
	REQUIRE(empty.settings.tmsrv.security.mac_block.empty());

	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[[tmsrv.security.mac_block]]
address = [1, 2, 3, 4]

[[tmsrv.security.mac_block]]
address = [0, 255, 16, 7]
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::GameServer);

	INFO(result.error);
	REQUIRE(result.ok);
	REQUIRE(result.settings.tmsrv.security.mac_block.size() == 2);
	REQUIRE(result.settings.tmsrv.security.mac_block[0].address
		== std::array<std::int32_t, 4>{1, 2, 3, 4});
	REQUIRE(result.settings.tmsrv.security.mac_block[1].address
		== std::array<std::int32_t, 4>{0, 255, 16, 7});
}

TEST_CASE("settings rejects a MAC entry without exactly four octets",
	"[settings][security][validation]")
{
	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[[tmsrv.security.mac_block]]
address = [1, 2, 3]
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("tmsrv.security.mac_block[0].address")
		!= std::string::npos);
	REQUIRE(result.error.find("found 3 entries") != std::string::npos);
	REQUIRE(result.error.find("4 values in 0-255") != std::string::npos);
}

TEST_CASE("settings rejects an out-of-range MAC octet",
	"[settings][security][validation]")
{
	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[[tmsrv.security.mac_block]]
address = [1, 256, 3, 4]
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("tmsrv.security.mac_block[0].address[1]")
		!= std::string::npos);
	REQUIRE(result.error.find("0-255") != std::string::npos);
}

TEST_CASE("settings rejects an unknown key inside a MAC entry",
	"[settings][security][validation]")
{
	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[[tmsrv.security.mac_block]]
address = [1, 2, 3, 4]
mask = [255, 255, 255, 255]
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("unknown key") != std::string::npos);
	REQUIRE(result.error.find("tmsrv.security.mac_block[0].mask")
		!= std::string::npos);
}

TEST_CASE("settings rejects more than 200 MAC entries",
	"[settings][security][validation]")
{
	std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"
)";

	for (int i = 0; i < 201; ++i)
	{
		document += "\n[[tmsrv.security.mac_block]]\n";
		document += "address = [0, 0, 0, " + std::to_string(i % 256)
			+ "]\n";
	}

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("tmsrv.security.mac_block") != std::string::npos);
	REQUIRE(result.error.find("found 201 entries") != std::string::npos);
	REQUIRE(result.error.find("0-200 entries") != std::string::npos);
}

TEST_CASE("mac block list expands into the fixed legacy table",
	"[settings][security]")
{
	config::SecuritySettings security;

	config::MacBlockEntry first;
	first.address = {1, 2, 3, 4};
	security.mac_block.push_back(first);

	config::MacBlockEntry second;
	second.address = {255, 16, 0, 7};
	security.mac_block.push_back(second);

	const config::MacBlockTable table = config::BuildMacBlockTable(security);

	REQUIRE(table.size() == static_cast<std::size_t>(
		config::kMacBlockEntries));
	REQUIRE(table[0] == std::array<std::int32_t, 4>{1, 2, 3, 4});
	REQUIRE(table[1] == std::array<std::int32_t, 4>{255, 16, 0, 7});

	for (std::size_t i = 2; i < table.size(); ++i)
		REQUIRE(table[i] == std::array<std::int32_t, 4>{0, 0, 0, 0});
}

TEST_CASE("settings accepts the DBSrv admin allowlist and defaults to empty",
	"[settings][admin]")
{
	const config::LoadResult empty = LoadAs(kValidDocument,
		config::ProcessKind::DbServer);

	INFO(empty.error);
	REQUIRE(empty.ok);
	REQUIRE(empty.settings.dbsrv.admin_ips.empty());

	const config::LoadResult result = LoadAs(
		AdminDocument("[\"127.0.0.1\", \"10.0.0.5\"]"),
		config::ProcessKind::DbServer);

	INFO(result.error);
	REQUIRE(result.ok);
	REQUIRE(result.settings.dbsrv.admin_ips.size() == 2);
	REQUIRE(result.settings.dbsrv.admin_ips[0] == "127.0.0.1");
	REQUIRE(result.settings.dbsrv.admin_ips[1] == "10.0.0.5");

	const config::LoadResult emptyList = LoadAs(AdminDocument("[]"),
		config::ProcessKind::DbServer);

	INFO(emptyList.error);
	REQUIRE(emptyList.ok);
	REQUIRE(emptyList.settings.dbsrv.admin_ips.empty());
}

TEST_CASE("settings rejects a malformed DBSrv admin address",
	"[settings][admin][validation]")
{
	const config::LoadResult result = LoadAs(
		AdminDocument("[\"127.0.0\"]"), config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("dbsrv.admin_ips[0]") != std::string::npos);
	REQUIRE(result.error.find("dotted-quad IPv4 address")
		!= std::string::npos);
}

TEST_CASE("settings rejects an out-of-range DBSrv admin octet",
	"[settings][admin][validation]")
{
	const config::LoadResult result = LoadAs(
		AdminDocument("[\"127.0.0.256\"]"), config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("dbsrv.admin_ips[0]") != std::string::npos);
	REQUIRE(result.error.find("dotted-quad IPv4 address")
		!= std::string::npos);
}

TEST_CASE("settings rejects a duplicate DBSrv admin address",
	"[settings][admin][validation]")
{
	const config::LoadResult result = LoadAs(
		AdminDocument("[\"127.0.0.1\", \"127.000.000.001\"]"),
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("dbsrv.admin_ips[1]") != std::string::npos);
	REQUIRE(result.error.find("duplicate of dbsrv.admin_ips[0]")
		!= std::string::npos);
}

TEST_CASE("settings rejects more than 10 DBSrv admin addresses",
	"[settings][admin][validation]")
{
	std::string addresses = "[";

	for (int i = 0; i < config::kMaxAdminIps + 1; ++i)
	{
		if (i != 0)
			addresses += ", ";

		addresses += "\"10.0.0." + std::to_string(i + 1) + "\"";
	}

	addresses += "]";

	const config::LoadResult result = LoadAs(AdminDocument(addresses),
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("dbsrv.admin_ips") != std::string::npos);
	REQUIRE(result.error.find("found 11 entries") != std::string::npos);
	REQUIRE(result.error.find("0-10 IPv4 addresses") != std::string::npos);
}

TEST_CASE("environment overrides win over the settings document",
	"[settings][precedence]")
{
	config::Environment env;
	env["W2PP_PG_HOST"] = "env-db";
	env["W2PP_PG_PORT"] = "6000";
	env["W2PP_PG_DATABASE"] = "env_db";
	env["W2PP_PG_USER"] = "env_user";
	env["W2PP_PG_SSLMODE"] = "require";
	env["W2PP_BCRYPT_COST"] = "13";
	env["W2PP_AUTH_MAX_FAILURES"] = "9";
	env["W2PP_AUTH_LOCKOUT_SECONDS"] = "60";
	env["W2PP_PG_CONNECT_TIMEOUT"] = "20";
	env["W2PP_PG_STATEMENT_TIMEOUT_MS"] = "1000";
	env["W2PP_PG_LOCK_TIMEOUT_MS"] = "3000";
	env["W2PP_PG_PASSWORD"] = "db-secret";

	std::string text = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[dbsrv]
host = "file-db"
port = 5433
database = "file_db"
user = "file_user"
sslmode = "disable"
bcrypt_cost = 10
auth_max_failures = 2
auth_lockout_seconds = 30
connect_timeout_seconds = 5
statement_timeout_ms = 900
lock_timeout_ms = 100

[tmsrv]
local_ip = "127.0.0.1"
)";

	const config::LoadResult result = LoadAs(text,
		config::ProcessKind::DbServer, env);

	INFO(result.error);
	REQUIRE(result.ok);

	const config::DbSettings &db = result.settings.dbsrv;
	REQUIRE(db.host == "env-db");
	REQUIRE(db.port == 6000);
	REQUIRE(db.database == "env_db");
	REQUIRE(db.user == "env_user");
	REQUIRE(db.sslmode == "require");
	REQUIRE(db.bcrypt_cost == 13);
	REQUIRE(db.auth_max_failures == 9);
	REQUIRE(db.auth_lockout_seconds == 60);
	REQUIRE(db.connect_timeout_seconds == 20);
	REQUIRE(db.statement_timeout_ms == 1000);
	REQUIRE(db.lock_timeout_ms == 3000);
	REQUIRE(db.password == "db-secret");
}

TEST_CASE("settings diagnostics never echo a secret", "[settings][secrets]")
{
	config::Environment env;
	env["W2PP_PG_PASSWORD"] = "hunter2-secret";
	env["W2PP_PG_PORT"] = "not-a-port";

	const config::LoadResult badPort = LoadAs(kValidDocument,
		config::ProcessKind::DbServer, env);

	REQUIRE_FALSE(badPort.ok);
	INFO(badPort.error);
	REQUIRE(badPort.error.find("W2PP_PG_PORT") != std::string::npos);
	REQUIRE(badPort.error.find("hunter2-secret") == std::string::npos);

	const std::string withPassword = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[dbsrv]
password = "leaky-secret"

[tmsrv]
local_ip = "127.0.0.1"
)";

	const config::LoadResult document = LoadAs(withPassword,
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(document.ok);
	INFO(document.error);
	REQUIRE(document.error.find("unknown key") != std::string::npos);
	REQUIRE(document.error.find("dbsrv.password") != std::string::npos);
	REQUIRE(document.error.find("leaky-secret") == std::string::npos);
}

TEST_CASE("redirect credentials come from the environment",
	"[settings][redirect]")
{
	config::Environment env;
	env["W2PP_REDIRECT_PASSWORD"] = "redirect-secret";

	const std::string document = R"(config_version = 1
[[server_list.groups]]
address = "127.0.0.1"

[dbsrv]
[dbsrv.redirect]
enabled = true
host = "redirect.example"
port = 9000
client_id = "client-1"

[tmsrv]
local_ip = "127.0.0.1"
)";

	const config::LoadResult result = LoadAs(document,
		config::ProcessKind::DbServer, env);

	INFO(result.error);
	REQUIRE(result.ok);
	REQUIRE(result.settings.dbsrv.redirect.password == "redirect-secret");

	const config::LoadResult missing = LoadAs(document,
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(missing.ok);
	INFO(missing.error);
	REQUIRE(missing.error.find("W2PP_REDIRECT_PASSWORD")
		!= std::string::npos);
	REQUIRE(missing.error.find("redirect-secret") == std::string::npos);
}

TEST_CASE("server list selects the group from a local address",
	"[settings][serverlist]")
{
	config::ServerListSettings list;

	config::ServerGroup group;
	group.address = "10.1.2.3";
	group.game_servers.push_back("10.1.2.4");
	list.groups.push_back(group);

	std::string matched;
	REQUIRE(config::MatchServerGroup(list, { "127.0.0.1", "10.1.2.3" },
		&matched) == 0);
	REQUIRE(matched == "10.1.2.3");

	REQUIRE(config::MatchServerGroup(list, { "192.168.1.5" },
		&matched) == -1);
}

TEST_CASE("loopback is always considered local", "[settings][serverlist]")
{
	config::ServerListSettings list;

	config::ServerGroup group;
	group.address = "127.0.0.1";
	list.groups.push_back(group);

	std::string matched;
	REQUIRE(config::MatchServerGroup(list, {}, &matched) == 0);
	REQUIRE(matched == "127.0.0.1");
}

TEST_CASE("server list derives the game-server index", "[settings][serverlist]")
{
	config::ServerListSettings list;

	config::ServerGroup first;
	first.address = "10.0.0.1";
	first.game_servers = { "10.0.0.2", "10.0.0.3" };
	list.groups.push_back(first);

	config::ServerGroup second;
	second.address = "10.1.0.1";
	second.game_servers = { "10.1.0.2" };
	list.groups.push_back(second);

	const config::ServerSelection selection =
		config::SelectGameServer(list, "10.0.0.3");

	REQUIRE(selection.group == 0);
	REQUIRE(selection.server_index == 1);
	REQUIRE(selection.db_address == "10.0.0.1");

	const config::ServerSelection unmatched =
		config::SelectGameServer(list, "10.9.9.9");

	REQUIRE(unmatched.group == -1);
	REQUIRE(unmatched.server_index == -1);
}

TEST_CASE("server list rejects too many groups or peers",
	"[settings][serverlist]")
{
	std::string groups = "config_version = 1\n";

	for (int i = 0; i < config::kMaxServerGroups + 1; ++i)
	{
		groups += "[[server_list.groups]]\n";
		groups += "address = \"127.0.0.1\"\n";
	}

	groups += "\n[dbsrv]\n\n[tmsrv]\nlocal_ip = \"127.0.0.1\"\n";

	const config::LoadResult tooManyGroups = LoadAs(groups,
		config::ProcessKind::DbServer);

	REQUIRE_FALSE(tooManyGroups.ok);
	INFO(tooManyGroups.error);
	REQUIRE(tooManyGroups.error.find("server_list.groups")
		!= std::string::npos);

	std::string peers = "config_version = 1\n[[server_list.groups]]\n";
	peers += "address = \"127.0.0.1\"\ngame_servers = [";

	for (int i = 0; i < config::kMaxGameServersPerGroup + 1; ++i)
	{
		if (i != 0)
			peers += ", ";

		peers += "\"10.0.0." + std::to_string(i + 1) + "\"";
	}

	peers += "]\n\n[dbsrv]\n\n[tmsrv]\nlocal_ip = \"127.0.0.1\"\n";

	const config::LoadResult tooManyPeers = LoadAs(peers,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(tooManyPeers.ok);
	INFO(tooManyPeers.error);
	REQUIRE(tooManyPeers.error.find("server_list.groups[0].game_servers")
		!= std::string::npos);
}

TEST_CASE("runtime overrides preserve sections and survive an interrupted write",
	"[settings][runtime]")
{
	namespace fs = std::filesystem;

	const fs::path directory = fs::temp_directory_path()
		/ "w2pp_runtime_tests";
	std::error_code code;
	fs::remove_all(directory, code);
	fs::create_directories(directory, code);

	const std::string path = (directory / "runtime.toml").string();

	config::GameSettings game;
	game.party_bonus = 140;
	game.potion_delay = 700;

	std::string error;

	REQUIRE(config::SaveRuntimeSapphire(path, 12, &error));
	REQUIRE(config::SaveRuntimeGame(path, game, &error));

	config::RuntimeLoadResult loaded = config::LoadRuntime(path);
	INFO(loaded.error);
	REQUIRE(loaded.ok);
	REQUIRE(loaded.present);
	REQUIRE(loaded.overrides.has_sapphire);
	REQUIRE(loaded.overrides.sapphire == 12);
	REQUIRE(loaded.overrides.has_game);
	REQUIRE(loaded.overrides.game.party_bonus == 140);
	REQUIRE(loaded.overrides.game.potion_delay == 700);

	config::Settings settings;
	settings.tmsrv.game.party_bonus = 100;
	config::ApplyRuntimeGame(loaded.overrides, &settings);
	REQUIRE(settings.tmsrv.game.party_bonus == 140);

	// A stale/partial temporary file from a crashed write does not affect the
	// previous complete document.
	{
		std::ofstream partial(path + ".tmp", std::ios::binary | std::ios::trunc);
		partial << "[dbsrv]\nsapphire =";
	}

	loaded = config::LoadRuntime(path);
	REQUIRE(loaded.ok);
	REQUIRE(loaded.overrides.sapphire == 12);
	REQUIRE(loaded.overrides.game.party_bonus == 140);

	fs::remove_all(directory, code);
}

TEST_CASE("saving one runtime section keeps the other", "[settings][runtime]")
{
	namespace fs = std::filesystem;

	const fs::path directory = fs::temp_directory_path()
		/ "w2pp_runtime_sections";
	std::error_code code;
	fs::remove_all(directory, code);
	fs::create_directories(directory, code);

	const std::string path = (directory / "runtime.toml").string();

	std::string error;
	config::GameSettings game;
	game.party_bonus = 130;

	REQUIRE(config::SaveRuntimeGame(path, game, &error));
	REQUIRE(config::SaveRuntimeSapphire(path, 32, &error));

	const config::RuntimeLoadResult loaded = config::LoadRuntime(path);
	REQUIRE(loaded.ok);
	REQUIRE(loaded.overrides.has_sapphire);
	REQUIRE(loaded.overrides.sapphire == 32);
	REQUIRE(loaded.overrides.has_game);
	REQUIRE(loaded.overrides.game.party_bonus == 130);

	fs::remove_all(directory, code);
}

TEST_CASE("settings defaults the log policy", "[settings][logs]")
{
	const config::LoadResult result = LoadAs(kValidDocument,
		config::ProcessKind::GameServer);

	REQUIRE(result.ok);
	REQUIRE(result.settings.logs.keep_days == 14);
	REQUIRE(result.settings.logs.max_file_mb == 64);
}

TEST_CASE("settings rejects an out-of-range log policy", "[settings][logs]")
{
	{
		std::string text = kValidDocument;
		text += "\n[logs]\nkeep_days = 0\n";

		const config::LoadResult result = LoadAs(text,
			config::ProcessKind::GameServer);

		REQUIRE_FALSE(result.ok);
		INFO(result.error);
		REQUIRE(result.error.find("logs.keep_days") != std::string::npos);
		REQUIRE(result.error.find("1-3650") != std::string::npos);
	}

	{
		std::string text = kValidDocument;
		text += "\n[logs]\nmax_file_mb = 2048\n";

		const config::LoadResult result = LoadAs(text,
			config::ProcessKind::GameServer);

		REQUIRE_FALSE(result.ok);
		INFO(result.error);
		REQUIRE(result.error.find("logs.max_file_mb") != std::string::npos);
		REQUIRE(result.error.find("1-1024") != std::string::npos);
	}
}

TEST_CASE("settings rejects an unknown key inside the log policy",
	"[settings][logs]")
{
	std::string text = kValidDocument;
	text += "\n[logs]\nretain_months = 3\n";

	const config::LoadResult result = LoadAs(text,
		config::ProcessKind::GameServer);

	REQUIRE_FALSE(result.ok);
	INFO(result.error);
	REQUIRE(result.error.find("logs.retain_months") != std::string::npos);
}

TEST_CASE("the shipped sample document loads for both processes",
	"[settings][sample]")
{
	const std::string path =
		std::string(W2PP_SOURCE_DIR) + "/settings.sample.toml";

	const config::LoadResult db = config::Load(path, config::Environment(),
		config::ProcessKind::DbServer);
	INFO(db.error);
	REQUIRE(db.ok);

	const config::LoadResult game = config::Load(path, config::Environment(),
		config::ProcessKind::GameServer);
	INFO(game.error);
	REQUIRE(game.ok);

	REQUIRE(db.settings.logs.keep_days == 14);
	REQUIRE(db.settings.content.root == "data");
	REQUIRE(db.settings.content.manifest == "manifest.toml");
}

TEST_CASE("each process writes only its own runtime overrides file",
	"[settings][runtime]")
{
	namespace fs = std::filesystem;

	const fs::path directory = fs::temp_directory_path()
		/ "w2pp_runtime_split";
	std::error_code code;
	fs::remove_all(directory, code);
	fs::create_directories(directory, code);

	const fs::path settingsPath = directory / "settings.toml";
	{
		std::ofstream stream(settingsPath, std::ios::binary);
		stream << kValidDocument;
	}

	const std::string settingsBefore = ReadFile(settingsPath);

	platform::SetCurrentRoot(directory.string());

	std::string error;
	config::GameSettings game;
	game.party_bonus = 130;

	REQUIRE(config::SaveRuntimeGame(platform::RootPath(
		config::RuntimeFileName(config::ProcessKind::GameServer)), game,
		&error));
	REQUIRE(config::SaveRuntimeSapphire(platform::RootPath(
		config::RuntimeFileName(config::ProcessKind::DbServer)), 32, &error));

	const fs::path dbPath = directory
		/ config::RuntimeFileName(config::ProcessKind::DbServer);
	const fs::path tmPath = directory
		/ config::RuntimeFileName(config::ProcessKind::GameServer);

	REQUIRE(fs::exists(dbPath));
	REQUIRE(fs::exists(tmPath));
	REQUIRE_FALSE(fs::exists(directory / "runtime.toml"));

	const config::RuntimeLoadResult db = config::LoadRuntime(dbPath.string());
	REQUIRE(db.ok);
	REQUIRE(db.overrides.has_sapphire);
	REQUIRE(db.overrides.sapphire == 32);
	REQUIRE_FALSE(db.overrides.has_game);

	const config::RuntimeLoadResult tm = config::LoadRuntime(tmPath.string());
	REQUIRE(tm.ok);
	REQUIRE(tm.overrides.has_game);
	REQUIRE(tm.overrides.game.party_bonus == 130);
	REQUIRE_FALSE(tm.overrides.has_sapphire);

	REQUIRE(ReadFile(settingsPath) == settingsBefore);

	platform::SetCurrentRoot("");
	fs::remove_all(directory, code);
}
