/*
 * Entry point for the PostgreSQL integration tests.
 *
 * This file is compiled without the project's Win32-ABI layout flags on Linux
 * (see CMakeLists.txt): Catch2's Session/ConfigData carry `double` members, and
 * vcpkg builds Catch2 with the platform default alignment. Constructing the
 * session in a translation unit compiled with `-malign-double` would make the
 * two layouts disagree. Keep this file free of project headers that depend on
 * the legacy ABI.
 */

#include <catch2/catch_session.hpp>

#include <cstdio>
#include <cstdlib>

int main(int argc, char *argv[])
{
	const char *dsn = std::getenv("W2PP_TEST_DSN");

	if (dsn == nullptr || dsn[0] == '\0')
	{
		std::fprintf(stderr,
			"w2pp_db_tests: W2PP_TEST_DSN is not set; run through "
			"tests/db/run_db_tests.ps1 or tests/db/run_db_tests.sh\n");
		return 77;
	}

	return Catch::Session().run(argc, argv);
}
