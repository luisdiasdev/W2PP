/*
 * Consolidated server settings.
 *
 * One TOML document (`settings.toml`) describes the shared server list and the
 * DBSrv/TMSrv deployment and gameplay settings. The loader validates the whole
 * document against one declarative key table, applies the documented
 * environment overrides and returns a typed snapshot.
 *
 * This library deliberately does not include Basedef.h: its tests must stay
 * independent of the legacy ABI headers and their 32-bit layout flags.
 */

#ifndef W2PP_CONFIG_SETTINGS_H
#define W2PP_CONFIG_SETTINGS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace config
{

// The settings snapshot uses fixed-width integers explicitly. `int` is 32-bit
// on every supported target today, but the width is part of the contract (the
// values flow into the legacy `int` globals), so state it.
static_assert(sizeof(int) == sizeof(std::int32_t),
	"config settings assume a 32-bit int");

constexpr std::int32_t kConfigVersion = 1;

// Legacy limits preserved by the server list (Basedef.h).
constexpr std::int32_t kMaxServerGroups = 10;
constexpr std::int32_t kMaxGameServersPerGroup = 10;

constexpr std::int32_t kDropBonusCount = 64;
constexpr std::int32_t kTreasureSlots = 8;
constexpr std::int32_t kTreasureTargets = 5;
constexpr std::int32_t kMacBlockEntries = 200;
constexpr std::int32_t kMacBlockOctets = 4;
constexpr std::int32_t kMaxAdminIps = 10;

// Which process is loading the document. Each process validates its own
// required sections; the shared server list is parsed by both. The importer
// only needs the database section and skips server-only cross-field rules.
enum class ProcessKind
{
	DbServer,
	GameServer,
	Importer
};

struct ServerGroup
{
	std::string address;
	std::vector<std::string> game_servers;
};

struct ServerListSettings
{
	std::vector<ServerGroup> groups;
};

struct ContentSettings
{
	// Resolved relative to the runtime root, like settings.toml.
	std::string root = "data";
	std::string manifest = "manifest.toml";
	bool verify_hashes = false;
};

// How the servers bound their own log files. Rotation and retention happen in
// the process that owns the open handle, so these are policy, not a scheduler.
struct LogSettings
{
	std::int32_t keep_days = 14;
	std::int32_t max_file_mb = 64;
};

struct RedirectSettings
{
	bool enabled = false;
	std::string host;
	std::int32_t port = 0;
	std::string client_id;

	// Never read from the settings document; filled from the environment.
	std::string password;
};

struct DbSettings
{
	std::string host = "127.0.0.1";
	std::int32_t port = 5432;
	std::string database = "w2pp";
	std::string user = "w2pp";

	// Never read from the settings document; filled from the environment.
	std::string password;
	std::string sslmode = "prefer";

	std::int32_t bcrypt_cost = 12;
	std::int32_t auth_max_failures = 5;
	std::int32_t auth_lockout_seconds = 900;

	std::int32_t connect_timeout_seconds = 10;
	std::int32_t statement_timeout_ms = 5000;
	std::int32_t lock_timeout_ms = 2000;

	// DBSrv admin-IP allowlist. Absent or empty admits no admin address.
	std::vector<std::string> admin_ips;

	RedirectSettings redirect;
};

struct BillingSettings
{
	bool enabled = false;
	std::string host;
	std::int32_t port = 0;
};

struct TreasureEntry
{
	std::int32_t source = 0;
	std::array<std::int32_t, kTreasureTargets> index{};
	std::array<std::int32_t, kTreasureTargets> effect1{};
	std::array<std::int32_t, kTreasureTargets> value1{};
	std::array<std::int32_t, kTreasureTargets> effect2{};
	std::array<std::int32_t, kTreasureTargets> value2{};
	std::array<std::int32_t, kTreasureTargets> rates{};
};

struct MacBlockEntry
{
	std::array<std::int32_t, kMacBlockOctets> address{};
};

struct SecuritySettings
{
	std::vector<MacBlockEntry> mac_block;
};

struct GameSettings
{
	GameSettings()
	{
		drop_bonus.fill(100);
	}

	std::int32_t ev_index = 0;
	std::int32_t ev_delete = 0;
	std::int32_t ev_on = 0;
	std::int32_t ev_item = 0;
	std::int32_t ev_rate = 0;
	std::int32_t ev_start_index = 0;
	std::int32_t ev_current_index = 0;
	std::int32_t ev_end_index = 0;
	std::int32_t ev_notice = 1;

	std::int32_t double_mode = 0;
	std::int32_t dead_point = 1;
	std::int32_t dungeon_event = 1;
	std::int32_t stat_sapphire = 30;
	std::int32_t battle_royal_item = 0;

	std::int32_t bill_mode = 3;
	std::int32_t free_exp = 35;
	std::int32_t charsel_bill = 0;
	std::int32_t potion_count = 10;
	std::int32_t party_bonus = 100;
	std::int32_t guild_board = 0;

	std::array<std::int32_t, kDropBonusCount> drop_bonus{};
	std::array<TreasureEntry, kTreasureSlots> treasure{};

	std::int32_t party_dif = 150;
	std::int32_t kefra_status = 0;
	std::int32_t g_torre_hour = 22;
	std::int32_t rvr_hour = 22;
	std::int32_t drop_item = 0;
	std::int32_t br_hour = 19;
	std::int32_t max_nightmare = 3;
	std::int32_t potion_delay = 500;
};

struct TmsrvSettings
{
	std::string local_ip;
	BillingSettings billing;
	GameSettings game;
	SecuritySettings security;
};

// The legacy login check (TMSrv `pMac`) keeps a fixed table of 200 rows. The
// loader caps `tmsrv.security.mac_block` at the same count, so applying it is a
// copy: configured rows keep their order and the remaining rows stay all-zero,
// which the login loop skips.
using MacBlockRow = std::array<std::int32_t, kMacBlockOctets>;
using MacBlockTable = std::array<MacBlockRow, kMacBlockEntries>;

MacBlockTable BuildMacBlockTable(const SecuritySettings &security);

struct Settings
{
	std::int32_t config_version = kConfigVersion;
	ServerListSettings server_list;
	ContentSettings content;
	LogSettings logs;
	DbSettings dbsrv;
	TmsrvSettings tmsrv;
};

// Process environment used by the loader. Keeping it explicit makes the
// precedence rules testable without mutating the real process environment.
using Environment = std::map<std::string, std::string>;

Environment ProcessEnvironment();

struct Diagnostic
{
	std::string file;
	std::string key;
	std::int32_t line = 0;
	std::int32_t column = 0;
	std::string message;

	// One-line operator-facing text. Secret values never appear here.
	std::string Text() const;
};

struct LoadResult
{
	bool ok = false;
	Settings settings;
	Diagnostic diagnostic;
	std::string error;
};

/*
 * Parses, validates and resolves a settings document. On failure `diagnostic`
 * names the file, key (or environment variable), position and accepted range.
 */
LoadResult Load(const std::string &path, const Environment &env, ProcessKind kind);

// Same as Load for an in-memory document; `file` is used in diagnostics.
LoadResult LoadText(const std::string &text, const std::string &file,
	const Environment &env, ProcessKind kind);

// Writes a settings document. Secrets are never written.
bool Save(const Settings &settings, const std::string &path, std::string *error);

std::string Serialize(const Settings &settings);

// Applies only the documented environment overrides to an already loaded
// snapshot (used by tests and by callers that combine sources).
bool ApplyEnvironment(const Environment &env, Settings *settings, Diagnostic *diagnostic);

enum class ValueKind
{
	Integer,
	Boolean,
	String,
	StringArray,
	IntegerArray,
	Table,
	TableArray
};

struct KeySpec
{
	const char *path;        // dotted path; `[]` marks an array-of-tables element
	ValueKind kind;
	bool required;           // required for the process that owns the section
	const char *default_text;
	std::int64_t minimum;    // integers (TOML's integer domain)
	std::int64_t maximum;
	std::int32_t min_items;  // arrays: 0 when unspecified
	std::int32_t max_items;
	const char *choices;     // '|'-separated enumeration, or nullptr
	const char *accepted;    // operator-facing accepted range/enumeration
};

// The single declarative table of every supported key.
const KeySpec *SettingsKeys(std::size_t *count);

bool ParseIPv4(const std::string &text, std::array<unsigned char, 4> *out);
std::string IPv4ToString(const std::array<unsigned char, 4> &address);

// Validates one value against the declarative key table. Used by the loader
// and by the legacy migration tool. `error` receives an operator-facing
// description without any secret value.
bool CheckInteger(const std::string &path, std::int64_t value,
	std::string *error);
bool CheckString(const std::string &path, const std::string &value,
	std::string *error);

// DBSrv: selects the group whose own address matches one of the machine's
// local IPv4 addresses. 127.0.0.1 is always considered local. Returns the
// group index or -1 when no group matches.
std::int32_t MatchServerGroup(const ServerListSettings &list,
	const std::vector<std::string> &local_addresses,
	std::string *matched_address);

struct ServerSelection
{
	std::int32_t group = -1;
	std::int32_t server_index = -1; // game-server index within the group (0-based)
	std::string db_address;         // the selected group's own address
	std::string matched_address;    // the local address that selected the entry
};

// TMSrv: finds the game-server entry whose address equals |local_ip| and
// derives the group, the server index and the database address.
ServerSelection SelectGameServer(const ServerListSettings &list,
	const std::string &local_ip);

} // namespace config

#endif
