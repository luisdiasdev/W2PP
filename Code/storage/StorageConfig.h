/*
 * DBSrv storage configuration.
 *
 * `StorageConfig` is the narrow struct `Database` and `AccountRepository`
 * consume. DBSrv, dbimport and the tests fill it from the consolidated
 * settings snapshot; the legacy `Config.txt` keys no longer exist.
 */

#ifndef W2PP_STORAGE_CONFIG_H
#define W2PP_STORAGE_CONFIG_H

#include <cstdint>
#include <string>

namespace config
{
struct DbSettings;
}

namespace storage
{

struct StorageConfig
{
	// Connection
	std::string host = "127.0.0.1";
	std::int32_t port = 5432;
	std::string database = "w2pp";
	std::string user = "w2pp";
	std::string password;
	std::string sslmode = "prefer";

	// Credential policy
	std::int32_t bcrypt_cost = 12;
	std::int32_t auth_max_failures = 5;
	std::int32_t auth_lockout_seconds = 900;

	// Timeouts
	std::int32_t connect_timeout_seconds = 10;
	std::int32_t statement_timeout_ms = 5000;
	std::int32_t lock_timeout_ms = 2000;

	// Schema version this binary understands.
	static constexpr std::int32_t kSchemaContract = 1;
	static constexpr std::int32_t kMinBcryptCost = 10;
	static constexpr std::int32_t kMaxBcryptCost = 14;

	// "host:port/database" without credentials, safe for logs and errors.
	std::string Endpoint() const;
};

// Copies the [dbsrv] section into the struct consumed by the storage layer.
StorageConfig FromSettings(const config::DbSettings &settings);

} // namespace storage

#endif
