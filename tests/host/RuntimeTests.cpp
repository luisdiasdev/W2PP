#include <catch2/catch_test_macros.hpp>

#include "../../Code/config/Settings.h"
#include "../../Code/host/Runtime.h"
#include "../../Code/platform/Clock.h"
#include "../../Code/platform/Path.h"

#include <chrono>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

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

struct TempDir
{
	fs::path path;

	TempDir()
	{
		std::error_code ec;
		const fs::path base = fs::temp_directory_path(ec);
		path = base / ("w2pp_runtime_" +
			std::to_string(platform::MonotonicMs()) + "_" +
			std::to_string(reinterpret_cast<std::uintptr_t>(this)));
		fs::create_directories(path, ec);
	}

	~TempDir()
	{
		std::error_code ec;
		fs::remove_all(path, ec);
	}
};

void WriteDocument(const fs::path &root, const std::string &text)
{
	std::ofstream stream(root / "settings.toml", std::ios::binary);
	stream << text;
}

} // namespace

TEST_CASE("a resolved root names the document a boot and a check both read",
	"[runtime]")
{
	// Both entry points resolve the root the same way and join the same fixed
	// document name, so a passing check validates what a boot would load.
	TempDir valid;
	TempDir invalid;

	WriteDocument(valid.path, kValidDocument);
	WriteDocument(invalid.path, "config_version = 1\nunknown_key = 1\n");

	const std::string previousRoot = platform::CurrentRoot();

	const platform::RootResult validRoot =
		platform::ResolveRoot(valid.path.string());
	REQUIRE(validRoot.error.empty());
	REQUIRE(validRoot.source == "option");

	platform::SetCurrentRoot(validRoot.root);

	const config::LoadResult accepted = config::Load(
		platform::RootPath("settings.toml"), config::Environment(),
		config::ProcessKind::GameServer);
	REQUIRE(accepted.ok);

	platform::SetCurrentRoot(invalid.path.lexically_normal().string());

	const config::LoadResult rejected = config::Load(
		platform::RootPath("settings.toml"), config::Environment(),
		config::ProcessKind::GameServer);
	REQUIRE_FALSE(rejected.ok);
	REQUIRE(rejected.diagnostic.file ==
		(invalid.path.lexically_normal() / "settings.toml").string());

	platform::SetCurrentRoot(previousRoot);
}

TEST_CASE("runtime posts commands in submission order", "[runtime]")
{
	host::Runtime runtime;
	std::vector<int> order;

	runtime.Post([&]() { order.push_back(1); });
	runtime.Post([&]() { order.push_back(2); });
	runtime.Post([&]() { order.push_back(3); });
	runtime.Post([&]() { runtime.Stop(); });

	runtime.Run();

	REQUIRE(order.size() == 3);
	REQUIRE(order[0] == 1);
	REQUIRE(order[1] == 2);
	REQUIRE(order[2] == 3);
}

TEST_CASE("runtime ticks re-arm without overlapping", "[runtime]")
{
	host::Runtime runtime;
	int ticks = 0;
	bool insideHandler = false;
	bool overlapped = false;

	runtime.ScheduleTick(
		std::chrono::milliseconds(2),
		[&]()
		{
			if (insideHandler)
				overlapped = true;

			insideHandler = true;
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			++ticks;
			insideHandler = false;

			if (ticks == 3)
				runtime.RequestShutdown();
		});

	runtime.Run();

	REQUIRE(ticks == 3);
	REQUIRE_FALSE(overlapped);
	REQUIRE(runtime.IsShuttingDown());
}

TEST_CASE("runtime shutdown handler runs once", "[runtime]")
{
	host::Runtime runtime;
	int shutdownCalls = 0;

	runtime.SetShutdownHandler([&]() { ++shutdownCalls; });

	runtime.ScheduleTick(
		std::chrono::milliseconds(2),
		[&]() { runtime.RequestShutdown(); });

	runtime.Run();

	REQUIRE(shutdownCalls == 1);
	REQUIRE(runtime.IsShuttingDown());
}

TEST_CASE("runtime retimes a scheduled tick", "[runtime]")
{
	host::Runtime runtime;
	int ticks = 0;

	const host::Runtime::TickId tick = runtime.ScheduleTickWithId(
		std::chrono::milliseconds(5000),
		[&]()
		{
			++ticks;

			if (ticks == 3)
				runtime.RequestShutdown();
		});

	runtime.SetTickInterval(tick, std::chrono::milliseconds(2));
	runtime.Run();

	REQUIRE(ticks == 3);
	REQUIRE(runtime.IsShuttingDown());
}

TEST_CASE("runtime handles a shutdown signal", "[runtime]")
{
	host::Runtime runtime;
	int shutdownCalls = 0;

	runtime.SetShutdownHandler([&]() { ++shutdownCalls; });
	runtime.StartSignals();

	// Raise the same SIGINT the console maps Ctrl+C to. The asio signal set
	// dispatches it on the event loop and the runtime takes the shutdown path.
	runtime.Post([]() { std::raise(SIGINT); });

	runtime.Run();

	REQUIRE(shutdownCalls == 1);
	REQUIRE(runtime.IsShuttingDown());

	runtime.StopSignals();
}

TEST_CASE("runtime status snapshot is available without a window", "[runtime]")
{
	host::Runtime runtime;

	runtime.PublishStatus("group 1 index 2 users 3");
	REQUIRE(runtime.StatusSnapshot() == "group 1 index 2 users 3");
}
