/*
 * PostgreSQL integration tests for the storage layer.
 *
 * CTest runs this binary through tests/db/run_db_tests.{ps1,sh}, which starts
 * a throwaway PostgreSQL 19 container and exports W2PP_TEST_DSN. The entry
 * point lives in DbMain.cpp so the Catch2 session is built with the same ABI
 * as the vcpkg-built library.
 */

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "storage/Database.h"
#include "storage/StorageConfig.h"

#include "DbTestSupport.h"

TEST_CASE("compose database is reachable", "[db]")
{
	std::string error;
	storage::StorageConfig config = TestStorageConfig();

	storage::Database database;
	REQUIRE(database.Connect(config, &error));

	storage::Result result = database.Exec("SELECT 1");
	REQUIRE(result.Ok());
	REQUIRE(result.Rows() == 1);
	REQUIRE(result.Int32(0, 0) == 1);

	FAIL("deliberate CI failure drill: db-integration must fail this job and upload the log");

	database.Close();
}
