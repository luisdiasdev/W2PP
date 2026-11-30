#include "StorageConfig.h"

#include "config/Settings.h"

namespace storage
{

std::string StorageConfig::Endpoint() const
{
	return host + ":" + std::to_string(port) + "/" + database;
}

StorageConfig FromSettings(const config::DbSettings &settings)
{
	StorageConfig config;

	config.host = settings.host;
	config.port = settings.port;
	config.database = settings.database;
	config.user = settings.user;
	config.password = settings.password;
	config.sslmode = settings.sslmode;

	config.bcrypt_cost = settings.bcrypt_cost;
	config.auth_max_failures = settings.auth_max_failures;
	config.auth_lockout_seconds = settings.auth_lockout_seconds;

	config.connect_timeout_seconds = settings.connect_timeout_seconds;
	config.statement_timeout_ms = settings.statement_timeout_ms;
	config.lock_timeout_ms = settings.lock_timeout_ms;

	return config;
}

} // namespace storage
