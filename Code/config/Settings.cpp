#include "Settings.h"

#include "RuntimeSettings.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <optional>
#include <sstream>
#include <utility>

namespace config
{
namespace
{

// ---------------------------------------------------------------------------
// Declarative key table
// ---------------------------------------------------------------------------

const KeySpec kKeys[] =
{
	{ "config_version", ValueKind::Integer, true, "1", 1, 1000000000, 0, 0, nullptr, "1" },

	{ "server_list", ValueKind::Table, true, "", 0, 0, 0, 0, nullptr, "" },
	{ "server_list.groups", ValueKind::TableArray, true, "", 0, 0, 1, kMaxServerGroups,
		nullptr, "1-10 groups" },
	{ "server_list.groups[].address", ValueKind::String, true, "", 0, 0, 0, 0,
		nullptr, "an IPv4 address" },
	{ "server_list.groups[].game_servers", ValueKind::StringArray, false, "", 0, 0,
		0, kMaxGameServersPerGroup, nullptr, "0-10 IPv4 addresses" },

	{ "content", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, "" },
	{ "content.root", ValueKind::String, false, "data", 0, 0, 0, 0,
		nullptr, "a directory path below the runtime root, or an absolute path" },
	{ "content.manifest", ValueKind::String, false, "manifest.toml",
		0, 0, 0, 0, nullptr, "a manifest path below the content root" },
	{ "content.verify_hashes", ValueKind::Boolean, false, "false", 0, 0, 0, 0,
		nullptr, "true or false" },

	{ "logs", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, "" },
	{ "logs.keep_days", ValueKind::Integer, false, "14", 1, 3650, 0, 0,
		nullptr, "1-3650 days" },
	{ "logs.max_file_mb", ValueKind::Integer, false, "64", 1, 1024, 0, 0,
		nullptr, "1-1024 megabytes" },

	{ "dbsrv", ValueKind::Table, true, "", 0, 0, 0, 0, nullptr, "" },
	{ "dbsrv.host", ValueKind::String, false, "127.0.0.1", 0, 0, 0, 0, nullptr, "a host name or address" },
	{ "dbsrv.port", ValueKind::Integer, false, "5432", 1, 65535, 0, 0, nullptr, "1-65535" },
	{ "dbsrv.database", ValueKind::String, false, "w2pp", 0, 0, 0, 0, nullptr, "a database name" },
	{ "dbsrv.user", ValueKind::String, false, "w2pp", 0, 0, 0, 0, nullptr, "a user name" },
	{ "dbsrv.sslmode", ValueKind::String, false, "prefer", 0, 0, 0, 0,
		"disable|allow|prefer|require|verify-ca|verify-full",
		"disable, allow, prefer, require, verify-ca or verify-full" },
	{ "dbsrv.bcrypt_cost", ValueKind::Integer, false, "12", 10, 14, 0, 0, nullptr, "10-14" },
	{ "dbsrv.auth_max_failures", ValueKind::Integer, false, "5", 1, 1000, 0, 0,
		nullptr, "1-1000" },
	{ "dbsrv.auth_lockout_seconds", ValueKind::Integer, false, "900", 0, 31536000,
		0, 0, nullptr, "0-31536000" },
	{ "dbsrv.connect_timeout_seconds", ValueKind::Integer, false, "10", 1, 3600, 0, 0,
		nullptr, "1-3600" },
	{ "dbsrv.statement_timeout_ms", ValueKind::Integer, false, "5000", 1, 3600000, 0,
		0, nullptr, "1-3600000" },
	{ "dbsrv.lock_timeout_ms", ValueKind::Integer, false, "2000", 1, 3600000, 0, 0,
		nullptr, "1-3600000" },
	{ "dbsrv.admin_ips", ValueKind::StringArray, false, "", 0, 0, 0,
		kMaxAdminIps, nullptr, "0-10 IPv4 addresses" },

	{ "dbsrv.redirect", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, "" },
	{ "dbsrv.redirect.enabled", ValueKind::Boolean, false, "false", 0, 0, 0, 0,
		nullptr, "true or false" },
	{ "dbsrv.redirect.host", ValueKind::String, false, "", 0, 0, 0, 0, nullptr,
		"a host name or address" },
	{ "dbsrv.redirect.port", ValueKind::Integer, false, "0", 0, 65535, 0, 0, nullptr,
		"0-65535" },
	{ "dbsrv.redirect.client_id", ValueKind::String, false, "", 0, 0, 0, 0, nullptr,
		"a client identity" },

	{ "tmsrv", ValueKind::Table, true, "", 0, 0, 0, 0, nullptr, "" },
	{ "tmsrv.local_ip", ValueKind::String, true, "", 0, 0, 0, 0, nullptr,
		"an IPv4 address" },

	{ "tmsrv.billing", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, "" },
	{ "tmsrv.billing.enabled", ValueKind::Boolean, false, "false", 0, 0, 0, 0,
		nullptr, "true or false" },
	{ "tmsrv.billing.host", ValueKind::String, false, "", 0, 0, 0, 0, nullptr,
		"a host name or address" },
	{ "tmsrv.billing.port", ValueKind::Integer, false, "0", 0, 65535, 0, 0, nullptr,
		"0-65535" },

	{ "tmsrv.game", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, "" },
	{ "tmsrv.game.ev_index", ValueKind::Integer, false, "0", 0, 1000000000, 0, 0,
		nullptr, "0-1000000000" },
	{ "tmsrv.game.ev_delete", ValueKind::Integer, false, "0", 0, 1000000000, 0, 0,
		nullptr, "0-1000000000" },
	{ "tmsrv.game.ev_on", ValueKind::Integer, false, "0", 0, 1, 0, 0, nullptr, "0-1" },
	{ "tmsrv.game.ev_item", ValueKind::Integer, false, "0", 0, 65535, 0, 0, nullptr,
		"0-65535" },
	{ "tmsrv.game.ev_rate", ValueKind::Integer, false, "0", 0, 1000000, 0, 0, nullptr,
		"0-1000000" },
	{ "tmsrv.game.ev_start_index", ValueKind::Integer, false, "0", 0, 1000000000, 0,
		0, nullptr, "0-1000000000" },
	{ "tmsrv.game.ev_current_index", ValueKind::Integer, false, "0", 0, 1000000000, 0,
		0, nullptr, "0-1000000000" },
	{ "tmsrv.game.ev_end_index", ValueKind::Integer, false, "0", 0, 1000000000, 0, 0,
		nullptr, "0-1000000000" },
	{ "tmsrv.game.ev_notice", ValueKind::Integer, false, "1", 0, 1000000, 0, 0,
		nullptr, "0-1000000" },
	{ "tmsrv.game.double_mode", ValueKind::Integer, false, "0", 0, 100, 0, 0, nullptr,
		"0-100" },
	{ "tmsrv.game.dead_point", ValueKind::Integer, false, "1", 0, 100, 0, 0, nullptr,
		"0-100" },
	{ "tmsrv.game.dungeon_event", ValueKind::Integer, false, "1", 0, 100, 0, 0,
		nullptr, "0-100" },
	{ "tmsrv.game.stat_sapphire", ValueKind::Integer, false, "30", 0, 1000000, 0, 0,
		nullptr, "0-1000000" },
	{ "tmsrv.game.battle_royal_item", ValueKind::Integer, false, "0", 0, 65535, 0, 0,
		nullptr, "0-65535" },
	{ "tmsrv.game.bill_mode", ValueKind::Integer, false, "3", 0, 3, 0, 0, nullptr,
		"0-3" },
	{ "tmsrv.game.free_exp", ValueKind::Integer, false, "35", 0, 1000, 0, 0, nullptr,
		"0-1000" },
	{ "tmsrv.game.charsel_bill", ValueKind::Integer, false, "0", 0, 1, 0, 0, nullptr,
		"0-1" },
	{ "tmsrv.game.potion_count", ValueKind::Integer, false, "10", 0, 10000, 0, 0,
		nullptr, "0-10000" },
	{ "tmsrv.game.party_bonus", ValueKind::Integer, false, "100", 50, 200, 0, 0,
		nullptr, "50-200" },
	{ "tmsrv.game.guild_board", ValueKind::Integer, false, "0", 0, 1, 0, 0, nullptr,
		"0-1" },
	{ "tmsrv.game.drop_bonus", ValueKind::IntegerArray, false, "100 x64", 0, 9999,
		kDropBonusCount, kDropBonusCount, nullptr, "64 values in 0-9999" },
	{ "tmsrv.game.party_dif", ValueKind::Integer, false, "150", 0, 1000, 0, 0,
		nullptr, "0-1000" },
	{ "tmsrv.game.kefra_status", ValueKind::Integer, false, "0", 0, 1, 0, 0, nullptr,
		"0-1" },
	{ "tmsrv.game.g_torre_hour", ValueKind::Integer, false, "22", 0, 23, 0, 0,
		nullptr, "0-23" },
	{ "tmsrv.game.rvr_hour", ValueKind::Integer, false, "22", 0, 23, 0, 0, nullptr,
		"0-23" },
	{ "tmsrv.game.drop_item", ValueKind::Integer, false, "0", 0, 1, 0, 0, nullptr,
		"0-1" },
	{ "tmsrv.game.br_hour", ValueKind::Integer, false, "19", 0, 23, 0, 0, nullptr,
		"0-23" },
	{ "tmsrv.game.max_nightmare", ValueKind::Integer, false, "3", 0, 100, 0, 0,
		nullptr, "0-100" },
	{ "tmsrv.game.potion_delay", ValueKind::Integer, false, "500", 0, 100000, 0, 0,
		nullptr, "0-100000" },

	{ "tmsrv.game.treasure", ValueKind::TableArray, false, "", 0, 0, 0,
		kTreasureSlots, nullptr, "0-8 entries" },
	{ "tmsrv.game.treasure[].source", ValueKind::Integer, false, "0", 0, 65535, 0, 0,
		nullptr, "0-65535" },
	{ "tmsrv.game.treasure[].index", ValueKind::IntegerArray, false, "", 0, 65535,
		kTreasureTargets, kTreasureTargets, nullptr, "5 values in 0-65535" },
	{ "tmsrv.game.treasure[].effect1", ValueKind::IntegerArray, false, "", 0, 255,
		kTreasureTargets, kTreasureTargets, nullptr, "5 values in 0-255" },
	{ "tmsrv.game.treasure[].value1", ValueKind::IntegerArray, false, "", 0, 32767,
		kTreasureTargets, kTreasureTargets, nullptr, "5 values in 0-32767" },
	{ "tmsrv.game.treasure[].effect2", ValueKind::IntegerArray, false, "", 0, 255,
		kTreasureTargets, kTreasureTargets, nullptr, "5 values in 0-255" },
	{ "tmsrv.game.treasure[].value2", ValueKind::IntegerArray, false, "", 0, 32767,
		kTreasureTargets, kTreasureTargets, nullptr, "5 values in 0-32767" },
	{ "tmsrv.game.treasure[].rates", ValueKind::IntegerArray, false, "", 0, 1000000,
		kTreasureTargets, kTreasureTargets, nullptr, "5 values in 0-1000000" },

	{ "tmsrv.security", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, "" },
	{ "tmsrv.security.mac_block", ValueKind::TableArray, false, "", 0, 0, 0,
		kMacBlockEntries, nullptr, "0-200 entries" },
	{ "tmsrv.security.mac_block[].address", ValueKind::IntegerArray, true, "",
		0, 255, kMacBlockOctets, kMacBlockOctets, nullptr,
		"4 values in 0-255" },
};

struct SchemaNode
{
	const KeySpec *spec = nullptr;
	std::map<std::string, SchemaNode> children;
	bool array_of_tables = false;
};

void InsertPath(SchemaNode *root, const KeySpec *spec)
{
	SchemaNode *node = root;
	std::string path = spec->path;
	std::size_t begin = 0;

	while (begin <= path.size())
	{
		std::size_t end = path.find('.', begin);

		if (end == std::string::npos)
			end = path.size();

		std::string segment = path.substr(begin, end - begin);
		bool array = segment.size() > 2
			&& segment.compare(segment.size() - 2, 2, "[]") == 0;

		if (array)
			segment.resize(segment.size() - 2);

		SchemaNode &child = node->children[segment];

		if (array)
			child.array_of_tables = true;

		node = &child;

		if (end == path.size())
			break;

		begin = end + 1;
	}

	node->spec = spec;
}

const SchemaNode &Schema()
{
	static const SchemaNode root = []
	{
		SchemaNode node;
		for (const KeySpec &spec : kKeys)
			InsertPath(&node, &spec);
		return node;
	}();

	return root;
}

// ---------------------------------------------------------------------------
// Diagnostics
// ---------------------------------------------------------------------------

bool SectionOwned(const std::string &path, ProcessKind kind)
{
	if (kind != ProcessKind::GameServer && path.rfind("tmsrv", 0) == 0)
		return false;
	if (kind == ProcessKind::GameServer && path.rfind("dbsrv", 0) == 0)
		return false;
	return true;
}

Diagnostic MakeDiagnostic(const std::string &file, const std::string &key,
	const toml::source_region &region, std::string message)
{
	Diagnostic diagnostic;
	diagnostic.file = file;
	diagnostic.key = key;
	diagnostic.line = region.begin.line;
	diagnostic.column = region.begin.column;
	diagnostic.message = std::move(message);
	return diagnostic;
}

Diagnostic MakeMissing(const std::string &file, const std::string &key,
	const KeySpec &spec)
{
	Diagnostic diagnostic;
	diagnostic.file = file;
	diagnostic.key = key;
	diagnostic.message = spec.kind == ValueKind::Table
		|| spec.kind == ValueKind::TableArray
		? std::string("missing required section [") + key + "]"
		: std::string("missing required key");
	return diagnostic;
}

std::string AcceptedSuffix(const KeySpec &spec)
{
	if (spec.accepted == nullptr || spec.accepted[0] == '\0')
		return std::string();
	return std::string(" (accepted: ") + spec.accepted + ")";
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------

bool ValidateLeaf(const toml::node &value, const KeySpec &spec,
	const std::string &path, const std::string &file, Diagnostic *diagnostic)
{
	const auto &source = value.source();

	switch (spec.kind)
	{
	case ValueKind::Integer:
	{
		const std::optional<std::int64_t> number = value.value<std::int64_t>();

		if (!number)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				std::string("expected an integer"));
			return false;
		}

		if (*number < spec.minimum || *number > spec.maximum)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				"value " + std::to_string(*number) + " is outside "
				+ spec.accepted);
			return false;
		}

		return true;
	}

	case ValueKind::Boolean:
		if (!value.is_boolean())
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				std::string("expected a boolean"));
			return false;
		}
		return true;

	case ValueKind::String:
	{
		const std::optional<std::string> text = value.value<std::string>();

		if (!text)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				std::string("expected a string"));
			return false;
		}

		if (spec.choices != nullptr)
		{
			std::string choices = spec.choices;
			bool found = false;
			std::size_t begin = 0;

			while (begin <= choices.size())
			{
				std::size_t end = choices.find('|', begin);

				if (end == std::string::npos)
					end = choices.size();

				if (choices.substr(begin, end - begin) == *text)
				{
					found = true;
					break;
				}

				if (end == choices.size())
					break;

				begin = end + 1;
			}

			if (!found)
			{
				*diagnostic = MakeDiagnostic(file, path, source,
					"value \"" + *text + "\" is not accepted"
					+ AcceptedSuffix(spec));
				return false;
			}
		}

		return true;
	}

	case ValueKind::StringArray:
	{
		const toml::array *array = value.as_array();

		if (array == nullptr)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				std::string("expected an array of strings"));
			return false;
		}

		if (static_cast<std::int32_t>(array->size()) < spec.min_items
			|| static_cast<std::int32_t>(array->size()) > spec.max_items)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				"found " + std::to_string(array->size()) + " entries; expected "
				+ spec.accepted);
			return false;
		}

		for (std::size_t i = 0; i < array->size(); ++i)
		{
			if (!(*array)[i].is_string())
			{
				*diagnostic = MakeDiagnostic(file,
					path + "[" + std::to_string(i) + "]", (*array)[i].source(),
					std::string("expected a string"));
				return false;
			}
		}

		return true;
	}

	case ValueKind::IntegerArray:
	{
		const toml::array *array = value.as_array();

		if (array == nullptr)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				std::string("expected an array of integers"));
			return false;
		}

		if (static_cast<std::int32_t>(array->size()) < spec.min_items
			|| static_cast<std::int32_t>(array->size()) > spec.max_items)
		{
			*diagnostic = MakeDiagnostic(file, path, source,
				"found " + std::to_string(array->size()) + " entries; expected "
				+ spec.accepted);
			return false;
		}

		for (std::size_t i = 0; i < array->size(); ++i)
		{
			const std::optional<std::int64_t> number =
				(*array)[i].value<std::int64_t>();

			if (!number)
			{
				*diagnostic = MakeDiagnostic(file,
					path + "[" + std::to_string(i) + "]", (*array)[i].source(),
					std::string("expected an integer"));
				return false;
			}

			if (*number < spec.minimum || *number > spec.maximum)
			{
				*diagnostic = MakeDiagnostic(file,
					path + "[" + std::to_string(i) + "]", (*array)[i].source(),
					"value " + std::to_string(*number) + " is outside "
					+ spec.accepted);
				return false;
			}
		}

		return true;
	}

	case ValueKind::Table:
	case ValueKind::TableArray:
		break;
	}

	*diagnostic = MakeDiagnostic(file, path, source, "internal schema error");
	return false;
}

bool ValidateTable(const toml::table &table, const SchemaNode &schema,
	const std::string &prefix, const std::string &file, Diagnostic *diagnostic);

bool ValidateChild(const toml::node &value, const std::string &name,
	const SchemaNode &schema, const std::string &prefix, const std::string &file,
	Diagnostic *diagnostic)
{
	const std::string path = prefix.empty() ? name : prefix + "." + name;

	auto child = schema.children.find(name);

	if (child == schema.children.end())
	{
		std::string accepted;

		for (const auto &entry : schema.children)
		{
			if (!accepted.empty())
				accepted += ", ";
			accepted += entry.first;
		}

		*diagnostic = MakeDiagnostic(file, path, value.source(),
			"unknown key" + (accepted.empty()
				? std::string()
				: std::string(" (known keys: ") + accepted + ")"));
		return false;
	}

	const SchemaNode &node = child->second;

	if (node.spec == nullptr)
	{
		*diagnostic = MakeDiagnostic(file, path, value.source(),
			"internal schema error");
		return false;
	}

	const KeySpec &spec = *node.spec;

	if (spec.kind == ValueKind::Table)
	{
		const toml::table *nested = value.as_table();

		if (nested == nullptr)
		{
			*diagnostic = MakeDiagnostic(file, path, value.source(),
				std::string("expected a table"));
			return false;
		}

		return ValidateTable(*nested, node, path, file, diagnostic);
	}

	if (spec.kind == ValueKind::TableArray)
	{
		const toml::array *array = value.as_array();

		if (array == nullptr)
		{
			*diagnostic = MakeDiagnostic(file, path, value.source(),
				std::string("expected an array of tables"));
			return false;
		}

		if (static_cast<std::int32_t>(array->size()) < spec.min_items
			|| static_cast<std::int32_t>(array->size()) > spec.max_items)
		{
			*diagnostic = MakeDiagnostic(file, path, value.source(),
				"found " + std::to_string(array->size()) + " entries; expected "
				+ spec.accepted);
			return false;
		}

		for (std::size_t i = 0; i < array->size(); ++i)
		{
			const toml::table *element = (*array)[i].as_table();

			if (element == nullptr)
			{
				*diagnostic = MakeDiagnostic(file,
					path + "[" + std::to_string(i) + "]", (*array)[i].source(),
					std::string("expected a table"));
				return false;
			}

			if (!ValidateTable(*element, node,
					path + "[" + std::to_string(i) + "]", file, diagnostic))
				return false;
		}

		return true;
	}

	return ValidateLeaf(value, spec, path, file, diagnostic);
}

bool ValidateTable(const toml::table &table, const SchemaNode &schema,
	const std::string &prefix, const std::string &file, Diagnostic *diagnostic)
{
	for (const auto &entry : table)
	{
		if (!ValidateChild(entry.second, std::string(entry.first.str()), schema,
				prefix, file, diagnostic))
			return false;
	}
	return true;
}

bool CheckRequired(const toml::table &table, const SchemaNode &schema,
	const std::string &prefix, const std::string &file, ProcessKind kind,
	Diagnostic *diagnostic)
{
	for (const auto &entry : schema.children)
	{
		const SchemaNode &node = entry.second;
		const std::string path = prefix.empty()
			? entry.first : prefix + "." + entry.first;

		const toml::node *value = table.get(entry.first);

		if (value == nullptr)
		{
			if (node.spec != nullptr && node.spec->required
				&& SectionOwned(path, kind))
			{
				*diagnostic = MakeMissing(file, path, *node.spec);
				return false;
			}

			continue;
		}

		if (node.spec == nullptr)
			continue;

		if (node.spec->kind == ValueKind::Table)
		{
			if (!CheckRequired(*value->as_table(), node, path, file, kind,
					diagnostic))
				return false;
		}
		else if (node.spec->kind == ValueKind::TableArray)
		{
			const toml::array *array = value->as_array();

			for (std::size_t i = 0; i < array->size(); ++i)
			{
				if (!CheckRequired(*(*array)[i].as_table(), node,
						path + "[" + std::to_string(i) + "]", file, kind,
						diagnostic))
					return false;
			}
		}
	}

	return true;
}

bool ValidateAdminIps(const std::vector<std::string> &addresses,
	const std::string &file, Diagnostic *diagnostic)
{
	std::vector<std::array<unsigned char, 4>> seen;

	for (std::size_t index = 0; index < addresses.size(); ++index)
	{
		std::array<unsigned char, 4> address{};

		if (!ParseIPv4(addresses[index], &address))
		{
			diagnostic->file = file;
			diagnostic->key = "dbsrv.admin_ips[" + std::to_string(index) + "]";
			diagnostic->message = "value \"" + addresses[index]
				+ "\" is not a dotted-quad IPv4 address (accepted: four "
				"decimal octets 0-255 separated by dots)";
			return false;
		}

		for (std::size_t previous = 0; previous < seen.size(); ++previous)
		{
			if (seen[previous] != address)
				continue;

			diagnostic->file = file;
			diagnostic->key = "dbsrv.admin_ips[" + std::to_string(index) + "]";
			diagnostic->message = "duplicate of dbsrv.admin_ips["
				+ std::to_string(previous) + "] ("
				+ IPv4ToString(address) + ")";
			return false;
		}

		seen.push_back(address);
	}

	return true;
}

// ---------------------------------------------------------------------------
// Extraction
// ---------------------------------------------------------------------------

const toml::table *SubTable(const toml::table &table, const char *name)
{
	const toml::node *node = table.get(name);
	return node == nullptr ? nullptr : node->as_table();
}

std::int32_t IntOr(const toml::table &table, const char *name,
	std::int32_t fallback)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
		return fallback;

	const std::optional<std::int64_t> value = node->value<std::int64_t>();

	if (!value)
		return fallback;

	// Validation has already range-checked every settings integer. Keep the
	// narrowing explicit and fall back instead of truncating if a caller ever
	// bypasses validation.
	if (*value < std::numeric_limits<std::int32_t>::min()
		|| *value > std::numeric_limits<std::int32_t>::max())
		return fallback;

	return static_cast<std::int32_t>(*value);
}

std::string StringOr(const toml::table &table, const char *name,
	const std::string &fallback)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
		return fallback;

	const std::optional<std::string> value = node->value<std::string>();
	return value ? *value : fallback;
}

bool BoolOr(const toml::table &table, const char *name, bool fallback)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
		return fallback;

	const std::optional<bool> value = node->value<bool>();
	return value ? *value : fallback;
}

std::vector<std::string> StringArrayOr(const toml::table &table, const char *name)
{
	std::vector<std::string> out;
	const toml::node *node = table.get(name);

	if (node == nullptr)
		return out;

	const toml::array *array = node->as_array();

	if (array == nullptr)
		return out;

	for (const toml::node &element : *array)
	{
		const std::optional<std::string> value = element.value<std::string>();

		if (value)
			out.push_back(*value);
	}

	return out;
}

template <std::size_t N>
std::array<std::int32_t, N> IntArrayOr(const toml::table &table,
	const char *name, const std::array<std::int32_t, N> &fallback)
{
	std::array<std::int32_t, N> out = fallback;
	const toml::node *node = table.get(name);

	if (node == nullptr)
		return out;

	const toml::array *array = node->as_array();

	if (array == nullptr)
		return out;

	for (std::size_t i = 0; i < N && i < array->size(); ++i)
	{
		const std::optional<std::int64_t> value =
			(*array)[i].value<std::int64_t>();

		if (value && *value >= std::numeric_limits<std::int32_t>::min()
			&& *value <= std::numeric_limits<std::int32_t>::max())
			out[i] = static_cast<std::int32_t>(*value);
	}

	return out;
}

void PopulateGame(const toml::table &game, GameSettings *out)
{
	out->ev_index = IntOr(game, "ev_index", out->ev_index);
	out->ev_delete = IntOr(game, "ev_delete", out->ev_delete);
	out->ev_on = IntOr(game, "ev_on", out->ev_on);
	out->ev_item = IntOr(game, "ev_item", out->ev_item);
	out->ev_rate = IntOr(game, "ev_rate", out->ev_rate);
	out->ev_start_index = IntOr(game, "ev_start_index",
		out->ev_start_index);
	out->ev_current_index = IntOr(game, "ev_current_index",
		out->ev_current_index);
	out->ev_end_index = IntOr(game, "ev_end_index",
		out->ev_end_index);
	out->ev_notice = IntOr(game, "ev_notice", out->ev_notice);

	out->double_mode = IntOr(game, "double_mode", out->double_mode);
	out->dead_point = IntOr(game, "dead_point", out->dead_point);
	out->dungeon_event = IntOr(game, "dungeon_event",
		out->dungeon_event);
	out->stat_sapphire = IntOr(game, "stat_sapphire",
		out->stat_sapphire);
	out->battle_royal_item = IntOr(game, "battle_royal_item",
		out->battle_royal_item);

	out->bill_mode = IntOr(game, "bill_mode", out->bill_mode);
	out->free_exp = IntOr(game, "free_exp", out->free_exp);
	out->charsel_bill = IntOr(game, "charsel_bill",
		out->charsel_bill);
	out->potion_count = IntOr(game, "potion_count",
		out->potion_count);
	out->party_bonus = IntOr(game, "party_bonus",
		out->party_bonus);
	out->guild_board = IntOr(game, "guild_board",
		out->guild_board);

	out->drop_bonus = IntArrayOr(game, "drop_bonus", out->drop_bonus);

	const toml::node *treasureNode = game.get("treasure");
	const toml::array *treasure = treasureNode == nullptr
		? nullptr : treasureNode->as_array();

	if (treasure != nullptr)
	{
		for (std::size_t i = 0; i < treasure->size() && i < kTreasureSlots; ++i)
		{
			const toml::table *entry = (*treasure)[i].as_table();

			if (entry == nullptr)
				continue;

			TreasureEntry &target = out->treasure[i];

			target.source = IntOr(*entry, "source", 0);
			target.index = IntArrayOr(*entry, "index", target.index);
			target.effect1 = IntArrayOr(*entry, "effect1", target.effect1);
			target.value1 = IntArrayOr(*entry, "value1", target.value1);
			target.effect2 = IntArrayOr(*entry, "effect2", target.effect2);
			target.value2 = IntArrayOr(*entry, "value2", target.value2);
			target.rates = IntArrayOr(*entry, "rates", target.rates);
		}
	}

	out->party_dif = IntOr(game, "party_dif", out->party_dif);
	out->kefra_status = IntOr(game, "kefra_status",
		out->kefra_status);
	out->g_torre_hour = IntOr(game, "g_torre_hour",
		out->g_torre_hour);
	out->rvr_hour = IntOr(game, "rvr_hour", out->rvr_hour);
	out->drop_item = IntOr(game, "drop_item", out->drop_item);
	out->br_hour = IntOr(game, "br_hour", out->br_hour);
	out->max_nightmare = IntOr(game, "max_nightmare",
		out->max_nightmare);
	out->potion_delay = IntOr(game, "potion_delay",
		out->potion_delay);
}

void PopulateSecurity(const toml::table &security, SecuritySettings *out)
{
	const toml::node *blockNode = security.get("mac_block");
	const toml::array *block = blockNode == nullptr
		? nullptr : blockNode->as_array();

	if (block == nullptr)
		return;

	out->mac_block.clear();

	for (const toml::node &element : *block)
	{
		const toml::table *entry = element.as_table();

		if (entry == nullptr)
			continue;

		MacBlockEntry target;
		target.address = IntArrayOr(*entry, "address", target.address);
		out->mac_block.push_back(target);
	}
}

void Populate(const toml::table &root, Settings *settings)
{
	settings->config_version = IntOr(root, "config_version",
		kConfigVersion);

	if (const toml::table *serverList = SubTable(root, "server_list"))
	{
		const toml::node *groupsNode = serverList->get("groups");
		const toml::array *groups = groupsNode == nullptr
			? nullptr : groupsNode->as_array();

		if (groups != nullptr)
		{
			for (const toml::node &groupNode : *groups)
			{
				const toml::table *group = groupNode.as_table();

				if (group == nullptr)
					continue;

				ServerGroup entry;
				entry.address = StringOr(*group, "address", std::string());
				entry.game_servers = StringArrayOr(*group, "game_servers");
				settings->server_list.groups.push_back(std::move(entry));
			}
		}
	}

	if (const toml::table *content = SubTable(root, "content"))
	{
		settings->content.root = StringOr(*content, "root",
			settings->content.root);
		settings->content.manifest = StringOr(*content, "manifest",
			settings->content.manifest);
		settings->content.verify_hashes = BoolOr(*content, "verify_hashes",
			settings->content.verify_hashes);
	}

	if (const toml::table *logs = SubTable(root, "logs"))
	{
		settings->logs.keep_days = IntOr(*logs, "keep_days",
			settings->logs.keep_days);
		settings->logs.max_file_mb = IntOr(*logs, "max_file_mb",
			settings->logs.max_file_mb);
	}

	if (const toml::table *db = SubTable(root, "dbsrv"))
	{
		settings->dbsrv.host = StringOr(*db, "host", settings->dbsrv.host);
		settings->dbsrv.port = IntOr(*db, "port",
			settings->dbsrv.port);
		settings->dbsrv.database = StringOr(*db, "database",
			settings->dbsrv.database);
		settings->dbsrv.user = StringOr(*db, "user", settings->dbsrv.user);
		settings->dbsrv.sslmode = StringOr(*db, "sslmode",
			settings->dbsrv.sslmode);
		settings->dbsrv.bcrypt_cost = IntOr(*db, "bcrypt_cost",
			settings->dbsrv.bcrypt_cost);
		settings->dbsrv.auth_max_failures = IntOr(*db,
			"auth_max_failures", settings->dbsrv.auth_max_failures);
		settings->dbsrv.auth_lockout_seconds = IntOr(*db,
			"auth_lockout_seconds", settings->dbsrv.auth_lockout_seconds);
		settings->dbsrv.connect_timeout_seconds = IntOr(*db,
			"connect_timeout_seconds", settings->dbsrv.connect_timeout_seconds);
		settings->dbsrv.statement_timeout_ms = IntOr(*db,
			"statement_timeout_ms", settings->dbsrv.statement_timeout_ms);
		settings->dbsrv.lock_timeout_ms = IntOr(*db,
			"lock_timeout_ms", settings->dbsrv.lock_timeout_ms);
		settings->dbsrv.admin_ips = StringArrayOr(*db, "admin_ips");

		if (const toml::table *redirect = SubTable(*db, "redirect"))
		{
			settings->dbsrv.redirect.enabled = BoolOr(*redirect, "enabled",
				settings->dbsrv.redirect.enabled);
			settings->dbsrv.redirect.host = StringOr(*redirect, "host",
				settings->dbsrv.redirect.host);
			settings->dbsrv.redirect.port = IntOr(*redirect,
				"port", settings->dbsrv.redirect.port);
			settings->dbsrv.redirect.client_id = StringOr(*redirect,
				"client_id", settings->dbsrv.redirect.client_id);
		}
	}

	if (const toml::table *tm = SubTable(root, "tmsrv"))
	{
		settings->tmsrv.local_ip = StringOr(*tm, "local_ip",
			settings->tmsrv.local_ip);

		if (const toml::table *billing = SubTable(*tm, "billing"))
		{
			settings->tmsrv.billing.enabled = BoolOr(*billing, "enabled",
				settings->tmsrv.billing.enabled);
			settings->tmsrv.billing.host = StringOr(*billing, "host",
				settings->tmsrv.billing.host);
			settings->tmsrv.billing.port = IntOr(*billing,
				"port", settings->tmsrv.billing.port);
		}

		if (const toml::table *game = SubTable(*tm, "game"))
			PopulateGame(*game, &settings->tmsrv.game);

		if (const toml::table *security = SubTable(*tm, "security"))
			PopulateSecurity(*security, &settings->tmsrv.security);
	}
}

// ---------------------------------------------------------------------------
// Environment overrides
// ---------------------------------------------------------------------------

const char *const kEnvironmentNames[] =
{
	"W2PP_PG_HOST",
	"W2PP_PG_PORT",
	"W2PP_PG_DATABASE",
	"W2PP_PG_USER",
	"W2PP_PG_PASSWORD",
	"PGPASSWORD",
	"W2PP_PG_SSLMODE",
	"W2PP_PG_CONNECT_TIMEOUT",
	"W2PP_PG_STATEMENT_TIMEOUT_MS",
	"W2PP_PG_LOCK_TIMEOUT_MS",
	"W2PP_BCRYPT_COST",
	"W2PP_AUTH_MAX_FAILURES",
	"W2PP_AUTH_LOCKOUT_SECONDS",
	"W2PP_REDIRECT_PASSWORD",
};

const std::string *EnvValue(const Environment &env, const char *name)
{
	const auto found = env.find(name);

	if (found == env.end() || found->second.empty())
		return nullptr;

	return &found->second;
}

bool EnvInt(const Environment &env, const char *name, std::int32_t minimum,
	std::int32_t maximum, std::int32_t *out, Diagnostic *diagnostic)
{
	const std::string *value = EnvValue(env, name);

	if (value == nullptr)
		return true;

	errno = 0;
	char *end = nullptr;
	const long long parsed = std::strtoll(value->c_str(), &end, 10);

	if (errno != 0 || end == value->c_str() || *end != '\0'
		|| parsed < minimum || parsed > maximum)
	{
		diagnostic->key = name;
		diagnostic->message = "must be a number between "
			+ std::to_string(minimum) + " and " + std::to_string(maximum);
		return false;
	}

	*out = static_cast<std::int32_t>(parsed);
	return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

const KeySpec *SettingsKeys(std::size_t *count)
{
	if (count != nullptr)
		*count = sizeof(kKeys) / sizeof(kKeys[0]);

	return kKeys;
}

std::string Diagnostic::Text() const
{
	std::ostringstream stream;

	if (!file.empty())
		stream << file;

	if (line > 0)
		stream << ":" << line << ":" << column;

	if (!file.empty() || line > 0)
		stream << ": ";

	if (!key.empty())
		stream << key << ": ";

	stream << message;
	return stream.str();
}

Environment ProcessEnvironment()
{
	Environment env;

	for (const char *name : kEnvironmentNames)
	{
		const char *value = std::getenv(name);

		if (value != nullptr && value[0] != '\0')
			env[name] = value;
	}

	return env;
}

bool ParseIPv4(const std::string &text, std::array<unsigned char, 4> *out)
{
	std::array<unsigned char, 4> address{};
	std::size_t position = 0;

	for (int part = 0; part < 4; ++part)
	{
		if (position >= text.size() || !std::isdigit(
				static_cast<unsigned char>(text[position])))
			return false;

		int value = 0;

		while (position < text.size()
			&& std::isdigit(static_cast<unsigned char>(text[position])))
		{
			value = value * 10 + (text[position] - '0');

			if (value > 255)
				return false;

			++position;
		}

		address[part] = static_cast<unsigned char>(value);

		if (part < 3)
		{
			if (position >= text.size() || text[position] != '.')
				return false;

			++position;
		}
	}

	if (position != text.size())
		return false;

	if (out != nullptr)
		*out = address;

	return true;
}

std::string IPv4ToString(const std::array<unsigned char, 4> &address)
{
	return std::to_string(address[0]) + "." + std::to_string(address[1]) + "."
		+ std::to_string(address[2]) + "." + std::to_string(address[3]);
}

namespace
{

const KeySpec *FindKey(const std::string &path)
{
	std::size_t count = 0;
	const KeySpec *keys = SettingsKeys(&count);

	for (std::size_t i = 0; i < count; ++i)
	{
		if (path == keys[i].path)
			return &keys[i];
	}

	return nullptr;
}

} // namespace

bool CheckInteger(const std::string &path, std::int64_t value, std::string *error)
{
	const KeySpec *spec = FindKey(path);

	if (spec == nullptr || spec->kind != ValueKind::Integer)
	{
		if (error != nullptr)
			*error = "unknown integer key " + path;
		return false;
	}

	if (value < spec->minimum || value > spec->maximum)
	{
		if (error != nullptr)
			*error = "value " + std::to_string(value) + " is outside "
				+ spec->accepted;
		return false;
	}

	return true;
}

bool CheckString(const std::string &path, const std::string &value,
	std::string *error)
{
	const KeySpec *spec = FindKey(path);

	if (spec == nullptr || spec->kind != ValueKind::String)
	{
		if (error != nullptr)
			*error = "unknown string key " + path;
		return false;
	}

	if (spec->choices != nullptr)
	{
		std::string choices = spec->choices;
		std::size_t begin = 0;

		while (begin <= choices.size())
		{
			std::size_t end = choices.find('|', begin);

			if (end == std::string::npos)
				end = choices.size();

			if (choices.substr(begin, end - begin) == value)
				return true;

			if (end == choices.size())
				break;

			begin = end + 1;
		}

		if (error != nullptr)
			*error = "value \"" + value + "\" is not accepted (accepted: "
				+ spec->accepted + ")";
		return false;
	}

	return true;
}

namespace
{

bool IsLoopback(const std::string &text)
{
	return text == "127.0.0.1" || text.rfind("127.", 0) == 0;
}

bool IsLocal(const std::vector<std::string> &local_addresses,
	const std::string &address)
{
	for (const std::string &local : local_addresses)
	{
		if (local == address)
			return true;
	}

	// A loopback address is always considered local.
	return IsLoopback(address);
}

} // namespace

std::int32_t MatchServerGroup(const ServerListSettings &list,
	const std::vector<std::string> &local_addresses,
	std::string *matched_address)
{
	for (std::size_t group = 0; group < list.groups.size(); ++group)
	{
		const std::string &own = list.groups[group].address;

		if (own.empty() || !IsLocal(local_addresses, own))
			continue;

		if (matched_address != nullptr)
			*matched_address = own;

		return static_cast<std::int32_t>(group);
	}

	return -1;
}

MacBlockTable BuildMacBlockTable(const SecuritySettings &security)
{
	MacBlockTable table{};

	for (std::size_t i = 0;
		i < security.mac_block.size() && i < table.size(); ++i)
		table[i] = security.mac_block[i].address;

	return table;
}

ServerSelection SelectGameServer(const ServerListSettings &list,
	const std::string &local_ip)
{
	ServerSelection selection;

	for (std::size_t group = 0; group < list.groups.size(); ++group)
	{
		const ServerGroup &entry = list.groups[group];

		for (std::size_t index = 0; index < entry.game_servers.size(); ++index)
		{
			if (entry.game_servers[index] != local_ip)
				continue;

			selection.group = static_cast<std::int32_t>(group);
			selection.server_index = static_cast<std::int32_t>(index);
			selection.db_address = entry.address;
			selection.matched_address = local_ip;
			return selection;
		}
	}

	return selection;
}

bool ApplyEnvironment(const Environment &env, Settings *settings,
	Diagnostic *diagnostic)
{
	if (settings == nullptr)
		return false;

	if (const std::string *value = EnvValue(env, "W2PP_PG_HOST"))
		settings->dbsrv.host = *value;

	if (!EnvInt(env, "W2PP_PG_PORT", 1, 65535, &settings->dbsrv.port,
			diagnostic))
		return false;

	if (const std::string *value = EnvValue(env, "W2PP_PG_DATABASE"))
		settings->dbsrv.database = *value;

	if (const std::string *value = EnvValue(env, "W2PP_PG_USER"))
		settings->dbsrv.user = *value;

	if (const std::string *value = EnvValue(env, "W2PP_PG_PASSWORD"))
		settings->dbsrv.password = *value;
	else if (const std::string *pg = EnvValue(env, "PGPASSWORD"))
		settings->dbsrv.password = *pg;

	if (const std::string *value = EnvValue(env, "W2PP_PG_SSLMODE"))
		settings->dbsrv.sslmode = *value;

	if (!EnvInt(env, "W2PP_PG_CONNECT_TIMEOUT", 1, 3600,
			&settings->dbsrv.connect_timeout_seconds, diagnostic))
		return false;

	if (!EnvInt(env, "W2PP_PG_STATEMENT_TIMEOUT_MS", 1, 3600000,
			&settings->dbsrv.statement_timeout_ms, diagnostic))
		return false;

	if (!EnvInt(env, "W2PP_PG_LOCK_TIMEOUT_MS", 1, 3600000,
			&settings->dbsrv.lock_timeout_ms, diagnostic))
		return false;

	if (!EnvInt(env, "W2PP_BCRYPT_COST", 10, 14,
			&settings->dbsrv.bcrypt_cost, diagnostic))
		return false;

	if (!EnvInt(env, "W2PP_AUTH_MAX_FAILURES", 1, 1000,
			&settings->dbsrv.auth_max_failures, diagnostic))
		return false;

	if (!EnvInt(env, "W2PP_AUTH_LOCKOUT_SECONDS", 0, 31536000,
			&settings->dbsrv.auth_lockout_seconds, diagnostic))
		return false;

	if (const std::string *value = EnvValue(env, "W2PP_REDIRECT_PASSWORD"))
		settings->dbsrv.redirect.password = *value;

	return true;
}

LoadResult LoadText(const std::string &text, const std::string &file,
	const Environment &env, ProcessKind kind)
{
	LoadResult result;

	toml::table root;

	try
	{
		root = toml::parse(text, file);
	}
	catch (const toml::parse_error &error)
	{
		result.diagnostic.file = file;
		result.diagnostic.line = error.source().begin.line;
		result.diagnostic.column = error.source().begin.column;
		result.diagnostic.message = std::string(error.description());
		result.error = result.diagnostic.Text();
		return result;
	}

	if (!ValidateTable(root, Schema(), std::string(), file, &result.diagnostic))
	{
		result.error = result.diagnostic.Text();
		return result;
	}

	if (!CheckRequired(root, Schema(), std::string(), file, kind,
			&result.diagnostic))
	{
		result.error = result.diagnostic.Text();
		return result;
	}

	Settings settings;
	Populate(root, &settings);

	// Unsupported version: newer than this binary understands.
	const std::int64_t version = IntOr(root, "config_version", kConfigVersion);

	if (version > kConfigVersion)
	{
		result.diagnostic.file = file;
		result.diagnostic.key = "config_version";
		result.diagnostic.message = "document version " + std::to_string(version)
			+ " is newer than this binary supports ("
			+ std::to_string(kConfigVersion) + "); upgrade the binary";
		result.error = result.diagnostic.Text();
		return result;
	}

	if (!ApplyEnvironment(env, &settings, &result.diagnostic))
	{
		result.error = result.diagnostic.Text();
		return result;
	}

	// Cross-field rules.
	if (kind == ProcessKind::DbServer && settings.dbsrv.redirect.enabled)
	{
		if (settings.dbsrv.redirect.host.empty())
		{
			result.diagnostic.key = "dbsrv.redirect.host";
			result.diagnostic.message =
				"must be set when dbsrv.redirect.enabled is true";
			result.error = result.diagnostic.Text();
			return result;
		}

		if (settings.dbsrv.redirect.port < 1)
		{
			result.diagnostic.key = "dbsrv.redirect.port";
			result.diagnostic.message =
				"must be 1-65535 when dbsrv.redirect.enabled is true";
			result.error = result.diagnostic.Text();
			return result;
		}

		if (settings.dbsrv.redirect.client_id.empty())
		{
			result.diagnostic.key = "dbsrv.redirect.client_id";
			result.diagnostic.message =
				"must be set when dbsrv.redirect.enabled is true";
			result.error = result.diagnostic.Text();
			return result;
		}

		if (settings.dbsrv.redirect.password.empty())
		{
			result.diagnostic.key = "W2PP_REDIRECT_PASSWORD";
			result.diagnostic.message =
				"must be set when dbsrv.redirect.enabled is true "
				"(the password is never read from the settings document)";
			result.error = result.diagnostic.Text();
			return result;
		}
	}

	if (kind == ProcessKind::GameServer && settings.tmsrv.billing.enabled)
	{
		if (settings.tmsrv.billing.host.empty())
		{
			result.diagnostic.key = "tmsrv.billing.host";
			result.diagnostic.message =
				"must be set when tmsrv.billing.enabled is true";
			result.error = result.diagnostic.Text();
			return result;
		}

		if (settings.tmsrv.billing.port < 1)
		{
			result.diagnostic.key = "tmsrv.billing.port";
			result.diagnostic.message =
				"must be 1-65535 when tmsrv.billing.enabled is true";
			result.error = result.diagnostic.Text();
			return result;
		}
	}

	// Server list addresses.
	for (std::size_t i = 0; i < settings.server_list.groups.size(); ++i)
	{
		const ServerGroup &group = settings.server_list.groups[i];

		if (!ParseIPv4(group.address, nullptr))
		{
			result.diagnostic.key = "server_list.groups["
				+ std::to_string(i) + "].address";
			result.diagnostic.message = "value \"" + group.address
				+ "\" is not an IPv4 address";
			result.error = result.diagnostic.Text();
			return result;
		}

		for (std::size_t j = 0; j < group.game_servers.size(); ++j)
		{
			if (!ParseIPv4(group.game_servers[j], nullptr))
			{
				result.diagnostic.key = "server_list.groups["
					+ std::to_string(i) + "].game_servers["
					+ std::to_string(j) + "]";
				result.diagnostic.message = "value \""
					+ group.game_servers[j] + "\" is not an IPv4 address";
				result.error = result.diagnostic.Text();
				return result;
			}
		}
	}

	if (!ValidateAdminIps(settings.dbsrv.admin_ips, file, &result.diagnostic))
	{
		result.error = result.diagnostic.Text();
		return result;
	}

	if (kind == ProcessKind::GameServer
		&& !ParseIPv4(settings.tmsrv.local_ip, nullptr))
	{
		result.diagnostic.key = "tmsrv.local_ip";
		result.diagnostic.message = "value \"" + settings.tmsrv.local_ip
			+ "\" is not an IPv4 address";
		result.error = result.diagnostic.Text();
		return result;
	}

	result.ok = true;
	result.settings = std::move(settings);
	return result;
}

LoadResult Load(const std::string &path, const Environment &env,
	ProcessKind kind)
{
	LoadResult result;

	if (path.empty())
	{
		result.diagnostic.file = "settings.toml";
		result.diagnostic.message = "no settings document was specified";
		result.error = result.diagnostic.Text();
		return result;
	}

	std::ifstream stream(path, std::ios::binary);

	if (!stream)
	{
		result.diagnostic.file = path;
		result.diagnostic.message = "cannot open the settings document";
		result.error = result.diagnostic.Text();
		return result;
	}

	std::ostringstream buffer;
	buffer << stream.rdbuf();

	return LoadText(buffer.str(), path, env, kind);
}

// ---------------------------------------------------------------------------
// Serialization
// ---------------------------------------------------------------------------

namespace
{

std::string Quote(const std::string &value)
{
	std::string out;
	out.reserve(value.size() + 2);
	out += '"';

	for (char character : value)
	{
		switch (character)
		{
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default: out += character; break;
		}
	}

	out += '"';
	return out;
}

template <typename T, std::size_t N>
std::string IntArrayText(const std::array<T, N> &values, std::size_t count = N)
{
	std::string out = "[";

	for (std::size_t i = 0; i < count; ++i)
	{
		if (i != 0)
			out += ", ";

		out += std::to_string(values[i]);
	}

	out += "]";
	return out;
}

bool WriteAtomic(const std::string &path, const std::string &text,
	std::string *error)
{
	const std::string temporary = path + ".tmp";

	{
		std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);

		if (!stream)
		{
			if (error != nullptr)
				*error = "cannot write " + temporary;
			return false;
		}

		stream.write(text.data(), static_cast<std::streamsize>(text.size()));
		stream.flush();

		if (!stream)
		{
			if (error != nullptr)
				*error = "cannot write " + temporary;
			return false;
		}
	}

	std::error_code code;
	std::filesystem::rename(temporary, path, code);

	if (code)
	{
		// Windows refuses to replace an existing file with rename.
		std::filesystem::remove(path, code);
		code.clear();
		std::filesystem::rename(temporary, path, code);

		if (code)
		{
			if (error != nullptr)
				*error = "cannot replace " + path + ": " + code.message();
			return false;
		}
	}

	return true;
}

void AppendGame(std::ostringstream &out, const GameSettings &game)
{
	out << "ev_index = " << game.ev_index << "\n";
	out << "ev_delete = " << game.ev_delete << "\n";
	out << "ev_on = " << game.ev_on << "\n";
	out << "ev_item = " << game.ev_item << "\n";
	out << "ev_rate = " << game.ev_rate << "\n";
	out << "ev_start_index = " << game.ev_start_index << "\n";
	out << "ev_current_index = " << game.ev_current_index << "\n";
	out << "ev_end_index = " << game.ev_end_index << "\n";
	out << "ev_notice = " << game.ev_notice << "\n";
	out << "double_mode = " << game.double_mode << "\n";
	out << "dead_point = " << game.dead_point << "\n";
	out << "dungeon_event = " << game.dungeon_event << "\n";
	out << "stat_sapphire = " << game.stat_sapphire << "\n";
	out << "battle_royal_item = " << game.battle_royal_item << "\n";
	out << "bill_mode = " << game.bill_mode << "\n";
	out << "free_exp = " << game.free_exp << "\n";
	out << "charsel_bill = " << game.charsel_bill << "\n";
	out << "potion_count = " << game.potion_count << "\n";
	out << "party_bonus = " << game.party_bonus << "\n";
	out << "guild_board = " << game.guild_board << "\n";
	out << "drop_bonus = " << IntArrayText(game.drop_bonus) << "\n";
	out << "party_dif = " << game.party_dif << "\n";
	out << "kefra_status = " << game.kefra_status << "\n";
	out << "g_torre_hour = " << game.g_torre_hour << "\n";
	out << "rvr_hour = " << game.rvr_hour << "\n";
	out << "drop_item = " << game.drop_item << "\n";
	out << "br_hour = " << game.br_hour << "\n";
	out << "max_nightmare = " << game.max_nightmare << "\n";
	out << "potion_delay = " << game.potion_delay << "\n\n";

	for (const TreasureEntry &treasure : game.treasure)
	{
		out << "[[tmsrv.game.treasure]]\n";
		out << "source = " << treasure.source << "\n";
		out << "index = " << IntArrayText(treasure.index) << "\n";
		out << "effect1 = " << IntArrayText(treasure.effect1) << "\n";
		out << "value1 = " << IntArrayText(treasure.value1) << "\n";
		out << "effect2 = " << IntArrayText(treasure.effect2) << "\n";
		out << "value2 = " << IntArrayText(treasure.value2) << "\n";
		out << "rates = " << IntArrayText(treasure.rates) << "\n\n";
	}
}

} // namespace

std::string Serialize(const Settings &settings)
{
	std::ostringstream out;

	out << "# W2PP server settings. Operator-owned; servers never rewrite it.\n";
	out << "# See docs/operations.md for the schema and precedence rules.\n\n";
	out << "config_version = " << settings.config_version << "\n\n";

	out << "[server_list]\n\n";

	for (const ServerGroup &group : settings.server_list.groups)
	{
		out << "[[server_list.groups]]\n";
		out << "address = " << Quote(group.address) << "\n";

		if (!group.game_servers.empty())
		{
			out << "game_servers = [";

			for (std::size_t i = 0; i < group.game_servers.size(); ++i)
			{
				if (i != 0)
					out << ", ";

				out << Quote(group.game_servers[i]);
			}

			out << "]\n";
		}

		out << "\n";
	}

	const DbSettings &db = settings.dbsrv;

	out << "[dbsrv]\n";
	out << "host = " << Quote(db.host) << "\n";
	out << "port = " << db.port << "\n";
	out << "database = " << Quote(db.database) << "\n";
	out << "user = " << Quote(db.user) << "\n";
	out << "sslmode = " << Quote(db.sslmode) << "\n";
	out << "bcrypt_cost = " << db.bcrypt_cost << "\n";
	out << "auth_max_failures = " << db.auth_max_failures << "\n";
	out << "auth_lockout_seconds = " << db.auth_lockout_seconds << "\n";
	out << "connect_timeout_seconds = " << db.connect_timeout_seconds << "\n";
	out << "statement_timeout_ms = " << db.statement_timeout_ms << "\n";
	out << "lock_timeout_ms = " << db.lock_timeout_ms << "\n";

	if (!db.admin_ips.empty())
	{
		out << "admin_ips = [";

		for (std::size_t i = 0; i < db.admin_ips.size(); ++i)
		{
			if (i != 0)
				out << ", ";

			out << Quote(db.admin_ips[i]);
		}

		out << "]\n";
	}

	out << "\n";

	out << "[dbsrv.redirect]\n";
	out << "enabled = " << (db.redirect.enabled ? "true" : "false") << "\n";
	out << "host = " << Quote(db.redirect.host) << "\n";
	out << "port = " << db.redirect.port << "\n";
	out << "client_id = " << Quote(db.redirect.client_id) << "\n\n";

	out << "[content]\n";
	out << "root = " << Quote(settings.content.root) << "\n";
	out << "manifest = " << Quote(settings.content.manifest) << "\n";
	out << "verify_hashes = "
		<< (settings.content.verify_hashes ? "true" : "false") << "\n\n";

	out << "[logs]\n";
	out << "keep_days = " << settings.logs.keep_days << "\n";
	out << "max_file_mb = " << settings.logs.max_file_mb << "\n\n";

	const TmsrvSettings &tm = settings.tmsrv;
	const GameSettings &game = tm.game;

	out << "[tmsrv]\n";
	out << "local_ip = " << Quote(tm.local_ip) << "\n\n";

	out << "[tmsrv.billing]\n";
	out << "enabled = " << (tm.billing.enabled ? "true" : "false") << "\n";
	out << "host = " << Quote(tm.billing.host) << "\n";
	out << "port = " << tm.billing.port << "\n\n";

	out << "[tmsrv.game]\n";
	AppendGame(out, game);

	out << "[tmsrv.security]\n\n";

	for (const MacBlockEntry &entry : tm.security.mac_block)
	{
		out << "[[tmsrv.security.mac_block]]\n";
		out << "address = " << IntArrayText(entry.address) << "\n\n";
	}

	return out.str();
}

bool Save(const Settings &settings, const std::string &path, std::string *error)
{
	return WriteAtomic(path, Serialize(settings), error);
}

// ---------------------------------------------------------------------------
// Runtime overrides
// ---------------------------------------------------------------------------

namespace
{

const KeySpec kRuntimeDbTable =
{
	"dbsrv", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, ""
};
const KeySpec kRuntimeTmsrvTable =
{
	"tmsrv", ValueKind::Table, false, "", 0, 0, 0, 0, nullptr, ""
};

const KeySpec kRuntimeSapphire =
{
	"dbsrv.sapphire", ValueKind::Integer, false, "8", 1, 64, 0, 0, nullptr, "1-64"
};

const SchemaNode &RuntimeSchema()
{
	static const SchemaNode root = []
	{
		SchemaNode node;

		SchemaNode &db = node.children["dbsrv"];
		db.spec = &kRuntimeDbTable;
		db.children["sapphire"].spec = &kRuntimeSapphire;

		SchemaNode &tm = node.children["tmsrv"];
		tm.spec = &kRuntimeTmsrvTable;
		tm.children["game"] =
			Schema().children.at("tmsrv").children.at("game");

		return node;
	}();

	return root;
}

} // namespace

std::string SerializeRuntime(const RuntimeOverrides &overrides)
{
	std::ostringstream out;

	out << "# W2PP runtime overrides. Owned by the servers; do not edit.\n\n";

	if (overrides.has_sapphire)
	{
		out << "[dbsrv]\n";
		out << "sapphire = " << overrides.sapphire << "\n\n";
	}

	if (overrides.has_game)
	{
		out << "[tmsrv.game]\n";
		AppendGame(out, overrides.game);
	}

	return out.str();
}

const char *RuntimeFileName(ProcessKind kind)
{
	switch (kind)
	{
	case ProcessKind::DbServer:
		return "dbsrv.runtime.toml";
	case ProcessKind::GameServer:
		return "tmsrv.runtime.toml";
	case ProcessKind::Importer:
		break;
	}

	return "dbsrv.runtime.toml";
}

RuntimeLoadResult LoadRuntime(const std::string &path)
{
	RuntimeLoadResult result;

	std::ifstream probe(path, std::ios::binary);

	if (!probe)
	{
		result.ok = true;
		result.present = false;
		return result;
	}

	std::ostringstream buffer;
	buffer << probe.rdbuf();

	toml::table root;

	try
	{
		root = toml::parse(buffer.str(), path);
	}
	catch (const toml::parse_error &error)
	{
		result.diagnostic.file = path;
		result.diagnostic.line = error.source().begin.line;
		result.diagnostic.column = error.source().begin.column;
		result.diagnostic.message = std::string(error.description());
		result.error = result.diagnostic.Text();
		return result;
	}

	if (!ValidateTable(root, RuntimeSchema(), std::string(), path,
			&result.diagnostic))
	{
		result.error = result.diagnostic.Text();
		return result;
	}

	if (const toml::table *db = SubTable(root, "dbsrv"))
	{
		const toml::node *sapphire = db->get("sapphire");

		if (sapphire != nullptr)
		{
			result.overrides.has_sapphire = true;
			result.overrides.sapphire = IntOr(*db, "sapphire",
				8);
		}
	}

	if (const toml::table *tm = SubTable(root, "tmsrv"))
	{
		if (const toml::table *game = SubTable(*tm, "game"))
		{
			result.overrides.has_game = true;
			PopulateGame(*game, &result.overrides.game);
		}
	}

	result.ok = true;
	result.present = true;
	return result;
}

bool SaveRuntime(const RuntimeOverrides &overrides, const std::string &path,
	std::string *error)
{
	return WriteAtomic(path, SerializeRuntime(overrides), error);
}

bool SaveRuntimeSapphire(const std::string &path, std::int32_t sapphire,
	std::string *error)
{
	RuntimeLoadResult current = LoadRuntime(path);

	if (!current.ok)
	{
		if (error != nullptr)
			*error = current.error;
		return false;
	}

	current.overrides.has_sapphire = true;
	current.overrides.sapphire = sapphire;
	return SaveRuntime(current.overrides, path, error);
}

bool SaveRuntimeGame(const std::string &path, const GameSettings &game,
	std::string *error)
{
	RuntimeLoadResult current = LoadRuntime(path);

	if (!current.ok)
	{
		if (error != nullptr)
			*error = current.error;
		return false;
	}

	current.overrides.has_game = true;
	current.overrides.game = game;
	return SaveRuntime(current.overrides, path, error);
}

void ApplyRuntimeGame(const RuntimeOverrides &overrides, Settings *settings)
{
	if (settings == nullptr || !overrides.has_game)
		return;

	settings->tmsrv.game = overrides.game;
}


} // namespace config
