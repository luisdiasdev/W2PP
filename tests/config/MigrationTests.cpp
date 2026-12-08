/*
 * Legacy settings migration tests.
 */

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include "config/LegacyMigration.h"
#include "config/RuntimeSettings.h"
#include "config/Settings.h"

namespace
{

namespace fs = std::filesystem;

struct TempTree
{
	fs::path root;

	TempTree()
	{
		static unsigned int counter = 0;
		root = fs::temp_directory_path()
			/ ("w2pp_migrate_" + std::to_string(++counter));
		std::error_code error;
		fs::remove_all(root, error);
		fs::create_directories(root);
	}

	~TempTree()
	{
		std::error_code error;
		fs::remove_all(root, error);
	}

	void Write(const std::string &name, const std::string &text) const
	{
		std::ofstream stream(root / name, std::ios::binary | std::ios::trunc);
		stream << text;
	}

	std::string Read(const std::string &name) const
	{
		std::ifstream stream(root / name, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(stream),
			std::istreambuf_iterator<char>());
	}

	bool Exists(const std::string &name) const
	{
		return fs::exists(root / name);
	}
};

std::string GameConfig()
{
	std::string text;

	text += "Drop Item Event Settings:\n";
	text += "   evindex 0   evdelete 0   evon 1   evitem 100   evrate 5   "
		"evstart 0 12 20 1\n";
	text += "Etc Event Settings:\n";
	text += "   double 0   deadpoint 1   dungeonevent 1   statsapphire 40    "
		"battleroyal 0\n";
	text += "Billing Settings:\n";
	text += "   billmode 2   freeexp 40   charselbill 0    potioncount 12   "
		"partybonus 140   guildboard 0\n";
	text += "Item Drop Bonus Settings:\n";

	for (int row = 0; row < 4; ++row)
	{
		text += "   ";

		for (int column = 0; column < 16; ++column)
		{
			if (column != 0)
				text += "  ";

			text += std::to_string(row == 0 && column == 5 ? 321 : 100);
		}

		text += "\n";
	}

	text += "Treasure Settings:\n";

	for (int slot = 0; slot < 8; ++slot)
	{
		text += slot == 0 ? "77 " : "0 ";

		for (int target = 0; target < 5; ++target)
		{
			const int base = slot == 0 ? 11 + target : 0;
			text += "  " + std::to_string(base) + " 1 2 3 4   ";
		}

		text += "\n";
		text += slot == 0
			? "       5                 6                 7                 "
			  "8                 9\n"
			: "       0                 0                 0                 "
			  "0                 0\n";
	}

	text += "Etc Settings:\n";
	text += "   partydif 160   kefrastatus 0   GTorreHour 21    RVRHour 20    "
		"DropItem 0   BRHour 18   maxNightmare 4   PotionDelay 700\n";

	return text;
}

void WriteLegacyTree(const TempTree &tree, const std::string &gameConfig)
{
	tree.Write("Config.txt",
		"Sapphire 16\n"
		"LastCapsule 7\n"
		"PgHost db.legacy\n"
		"PgPort 6543\n"
		"PgDatabase legacy_db\n"
		"PgUser legacy_user\n"
		"PgSslMode require\n"
		"BcryptCost 11\n"
		"AuthMaxFailures 6\n"
		"AuthLockoutSeconds 120\n"
		"PgConnectTimeout 20\n"
		"PgStatementTimeoutMs 1500\n"
		"PgLockTimeoutMs 500\n");

	tree.Write("serverlist.txt",
		"0 0 10.0.0.1\n"
		"0 1 10.0.0.2\n"
		"0 2 10.0.0.3\n"
		"1 0 10.1.0.1\n"
		"1 1 10.1.0.2\n");

	tree.Write("localip.txt", "10.0.0.2\n");
	tree.Write("biserver.txt", "10.0.0.9 9000\n");
	tree.Write("redirect.txt", "10.0.0.8 9001 client-x redirect-secret\n");
	tree.Write("gameconfig.txt", gameConfig);
}

config::Environment RedirectEnvironment()
{
	config::Environment env;
	env["W2PP_REDIRECT_PASSWORD"] = "redirect-secret";
	return env;
}

} // namespace

TEST_CASE("legacy tree migration reproduces the legacy semantics",
	"[migration][settings]")
{
	TempTree tree;
	WriteLegacyTree(tree, GameConfig());

	const config::MigrationResult result = config::MigrateLegacy(
		{ tree.root.string(), "", false }, RedirectEnvironment());

	INFO(result.error);
	REQUIRE(result.success);
	REQUIRE(result.wrote_settings);
	REQUIRE(result.wrote_db_runtime);
	REQUIRE(result.wrote_tm_runtime);
	REQUIRE(result.Rejected() == 0);
	REQUIRE(tree.Exists("settings.toml"));
	REQUIRE(tree.Exists("dbsrv.runtime.toml"));
	REQUIRE(tree.Exists("tmsrv.runtime.toml"));

	config::LoadResult loaded = config::Load(
		(tree.root / "settings.toml").string(), RedirectEnvironment(),
		config::ProcessKind::GameServer);

	INFO(loaded.error);
	REQUIRE(loaded.ok);

	config::RuntimeLoadResult runtime =
		config::LoadRuntime((tree.root / "tmsrv.runtime.toml").string());

	INFO(runtime.error);
	REQUIRE(runtime.ok);
	REQUIRE(runtime.present);
	REQUIRE(runtime.overrides.has_game);

	// Each process owns one document: the sapphire value belongs to DBSrv and
	// the gameplay values to TMSrv, so neither file carries the other section.
	{
		const config::RuntimeLoadResult dbRuntime = config::LoadRuntime(
			(tree.root / "dbsrv.runtime.toml").string());

		REQUIRE(dbRuntime.ok);
		REQUIRE(dbRuntime.present);
		REQUIRE(dbRuntime.overrides.has_sapphire);
		REQUIRE(dbRuntime.overrides.sapphire == 16);
		REQUIRE_FALSE(dbRuntime.overrides.has_game);
	}

	REQUIRE_FALSE(runtime.overrides.has_sapphire);

	config::ApplyRuntimeGame(runtime.overrides, &loaded.settings);

	const config::Settings &settings = loaded.settings;

	REQUIRE(settings.server_list.groups.size() == 2);
	REQUIRE(settings.server_list.groups[0].address == "10.0.0.1");
	REQUIRE(settings.server_list.groups[0].game_servers.size() == 2);
	REQUIRE(settings.server_list.groups[0].game_servers[1] == "10.0.0.3");
	REQUIRE(settings.server_list.groups[1].address == "10.1.0.1");

	REQUIRE(settings.dbsrv.host == "db.legacy");
	REQUIRE(settings.dbsrv.port == 6543);
	REQUIRE(settings.dbsrv.database == "legacy_db");
	REQUIRE(settings.dbsrv.user == "legacy_user");
	REQUIRE(settings.dbsrv.sslmode == "require");
	REQUIRE(settings.dbsrv.bcrypt_cost == 11);
	REQUIRE(settings.dbsrv.auth_max_failures == 6);
	REQUIRE(settings.dbsrv.auth_lockout_seconds == 120);
	REQUIRE(settings.dbsrv.connect_timeout_seconds == 20);
	REQUIRE(settings.dbsrv.statement_timeout_ms == 1500);
	REQUIRE(settings.dbsrv.lock_timeout_ms == 500);

	REQUIRE(settings.dbsrv.redirect.enabled);
	REQUIRE(settings.dbsrv.redirect.host == "10.0.0.8");
	REQUIRE(settings.dbsrv.redirect.port == 9001);
	REQUIRE(settings.dbsrv.redirect.client_id == "client-x");

	REQUIRE(settings.tmsrv.local_ip == "10.0.0.2");
	REQUIRE(settings.tmsrv.billing.enabled);
	REQUIRE(settings.tmsrv.billing.host == "10.0.0.9");
	REQUIRE(settings.tmsrv.billing.port == 9000);

	REQUIRE(settings.tmsrv.game.party_bonus == 140);
	REQUIRE(settings.tmsrv.game.free_exp == 40);
	REQUIRE(settings.tmsrv.game.bill_mode == 2);
	REQUIRE(settings.tmsrv.game.stat_sapphire == 40);
	REQUIRE(settings.tmsrv.game.ev_current_index == 12);
	REQUIRE(settings.tmsrv.game.ev_item == 100);
	REQUIRE(settings.tmsrv.game.drop_bonus[5] == 321);
	REQUIRE(settings.tmsrv.game.treasure[0].source == 77);
	REQUIRE(settings.tmsrv.game.treasure[0].index[0] == 11);
	REQUIRE(settings.tmsrv.game.treasure[0].rates[4] == 9);
	REQUIRE(settings.tmsrv.game.party_dif == 160);
	REQUIRE(settings.tmsrv.game.max_nightmare == 4);
	REQUIRE(settings.tmsrv.game.potion_delay == 700);

	// The legacy tree is untouched.
	REQUIRE(tree.Read("Config.txt").rfind("Sapphire 16", 0) == 0);
	REQUIRE(tree.Read("serverlist.txt").rfind("0 0 10.0.0.1", 0) == 0);
}

TEST_CASE("migration refuses to overwrite an existing document",
	"[migration][settings]")
{
	TempTree tree;
	WriteLegacyTree(tree, GameConfig());

	REQUIRE(config::MigrateLegacy({ tree.root.string(), "", false },
		RedirectEnvironment()).success);

	const std::string settingsBefore = tree.Read("settings.toml");
	const std::string dbRuntimeBefore = tree.Read("dbsrv.runtime.toml");
	const std::string tmRuntimeBefore = tree.Read("tmsrv.runtime.toml");

	const config::MigrationResult second = config::MigrateLegacy(
		{ tree.root.string(), "", false }, RedirectEnvironment());

	REQUIRE_FALSE(second.success);
	REQUIRE(second.Rejected() > 0);
	REQUIRE(second.error.find("refusing to overwrite") != std::string::npos);
	REQUIRE(tree.Read("settings.toml") == settingsBefore);
	REQUIRE(tree.Read("dbsrv.runtime.toml") == dbRuntimeBefore);
	REQUIRE(tree.Read("tmsrv.runtime.toml") == tmRuntimeBefore);
}

TEST_CASE("migration rejects an out-of-range legacy value",
	"[migration][settings]")
{
	TempTree tree;
	std::string gameConfig = GameConfig();

	const std::string valid = "partybonus 140";
	gameConfig.replace(gameConfig.find(valid), valid.size(),
		"partybonus 999");

	WriteLegacyTree(tree, gameConfig);

	const config::MigrationResult result = config::MigrateLegacy(
		{ tree.root.string(), "", false }, RedirectEnvironment());

	REQUIRE_FALSE(result.success);
	REQUIRE(result.Rejected() > 0);
	REQUIRE_FALSE(tree.Exists("settings.toml"));
	REQUIRE_FALSE(tree.Exists("dbsrv.runtime.toml"));
	REQUIRE_FALSE(tree.Exists("tmsrv.runtime.toml"));

	bool named = false;

	for (const config::MigrationEntry &entry : result.entries)
	{
		if (entry.status == config::MigrationStatus::Rejected
			&& entry.key == "tmsrv.game.party_bonus")
			named = true;
	}

	REQUIRE(named);
}

TEST_CASE("migration requires the redirect password from the environment",
	"[migration][settings]")
{
	TempTree tree;
	WriteLegacyTree(tree, GameConfig());

	const config::MigrationResult result = config::MigrateLegacy(
		{ tree.root.string(), "", false }, config::Environment());

	REQUIRE_FALSE(result.success);
	REQUIRE_FALSE(tree.Exists("settings.toml"));

	bool named = false;

	for (const config::MigrationEntry &entry : result.entries)
	{
		if (entry.status == config::MigrationStatus::Rejected
			&& entry.key == "W2PP_REDIRECT_PASSWORD")
			named = true;
	}

	REQUIRE(named);
}

TEST_CASE("migration dry-run reports without writing", "[migration][settings]")
{
	TempTree tree;
	WriteLegacyTree(tree, GameConfig());

	const config::MigrationResult result = config::MigrateLegacy(
		{ tree.root.string(), "", true }, RedirectEnvironment());

	REQUIRE(result.success);
	REQUIRE_FALSE(result.wrote_settings);
	REQUIRE_FALSE(result.wrote_db_runtime);
	REQUIRE_FALSE(result.wrote_tm_runtime);
	REQUIRE_FALSE(tree.Exists("settings.toml"));
	REQUIRE_FALSE(tree.Exists("dbsrv.runtime.toml"));
	REQUIRE_FALSE(tree.Exists("tmsrv.runtime.toml"));
}
