/*
 * Dated log sink: file naming, append semantics, rollover and retention.
 */

#include <catch2/catch_test_macros.hpp>

#include "host/LogSink.h"

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{

struct TempDir
{
	fs::path path;

	TempDir()
	{
		std::error_code ec;
		const fs::path base = fs::temp_directory_path(ec);
		path = base / ("w2pp_logsink_" +
			std::to_string(static_cast<unsigned long long>(std::time(nullptr))) + "_" +
			std::to_string(reinterpret_cast<std::uintptr_t>(this)));
		fs::create_directories(path, ec);
	}

	~TempDir()
	{
		std::error_code ec;
		fs::remove_all(path, ec);
	}
};

std::time_t MakeTime(int year, int month, int day, int hour = 12)
{
	std::tm value{};
	value.tm_year = year - 1900;
	value.tm_mon = month - 1;
	value.tm_mday = day;
	value.tm_hour = hour;
	value.tm_isdst = -1;
	return std::mktime(&value);
}

std::string ReadAll(const fs::path &path)
{
	std::ifstream stream(path, std::ios::binary);
	return std::string(std::istreambuf_iterator<char>(stream),
		std::istreambuf_iterator<char>());
}

std::vector<std::string> Names(const fs::path &directory)
{
	std::vector<std::string> names;

	for (const fs::directory_entry &entry : fs::directory_iterator(directory))
		names.push_back(entry.path().filename().string());

	return names;
}

void Touch(const fs::path &path, const std::string &content)
{
	std::ofstream stream(path, std::ios::binary);
	stream << content;
}

} // namespace

TEST_CASE("log sink names a file per instance, sink and day", "[logsink]")
{
	TempDir root;
	std::time_t now = MakeTime(2026, 1, 5);

	host::LogSinkOptions options;
	options.instance = "tmsrv";
	options.kind = host::LogSinkKind::Chat;
	options.directory = (root.path / "logs").string();

	host::LogSink sink;
	std::string error;

	REQUIRE(sink.Open(options, &error, [&]() { return now; }));
	INFO(error);
	REQUIRE(sink.IsOpen());
	REQUIRE(fs::path(sink.Path()).filename() == "tmsrv-chat-20260105.log");
	REQUIRE(fs::is_directory(root.path / "logs"));

	REQUIRE(sink.Write("first line"));
	REQUIRE(ReadAll(sink.Path()) == "first line\n");
}

TEST_CASE("log sink creates a missing directory below the root", "[logsink]")
{
	TempDir root;
	std::time_t now = MakeTime(2026, 3, 9);

	host::LogSinkOptions options;
	options.instance = "dbsrv";
	options.directory = (root.path / "logs").string();

	host::LogSink sink;
	std::string error;

	REQUIRE(sink.Open(options, &error, [&]() { return now; }));
	INFO(error);
	REQUIRE(fs::is_directory(root.path / "logs"));
	REQUIRE(sink.Write("entry"));

	host::LogSinkOptions bad;
	bad.instance = "";
	REQUIRE_FALSE(sink.Open(bad, &error, [&]() { return now; }));
	REQUIRE_FALSE(error.empty());
}

TEST_CASE("restarting on the same day appends to the day's file", "[logsink]")
{
	TempDir root;
	std::time_t now = MakeTime(2026, 2, 14);

	host::LogSinkOptions options;
	options.instance = "tmsrv";
	options.directory = (root.path / "logs").string();

	{
		host::LogSink first;
		REQUIRE(first.Open(options, nullptr, [&]() { return now; }));
		REQUIRE(first.Write("before restart"));
	}

	host::LogSink second;
	REQUIRE(second.Open(options, nullptr, [&]() { return now; }));
	REQUIRE(second.Write("after restart"));

	REQUIRE(Names(root.path / "logs").size() == 1);
	REQUIRE(ReadAll(second.Path()) == "before restart\nafter restart\n");
}

TEST_CASE("log sink rolls over when the date changes", "[logsink]")
{
	TempDir root;
	std::time_t now = MakeTime(2026, 4, 1, 23);

	host::LogSinkOptions options;
	options.instance = "tmsrv";
	options.kind = host::LogSinkKind::Day;
	options.directory = (root.path / "logs").string();

	host::LogSink sink;
	REQUIRE(sink.Open(options, nullptr, [&]() { return now; }));
	REQUIRE(sink.Write("first day"));
	REQUIRE(fs::path(sink.Path()).filename() == "tmsrv-day-20260401.log");

	now = MakeTime(2026, 4, 2, 1);

	REQUIRE(sink.Write("second day"));
	REQUIRE(fs::path(sink.Path()).filename() == "tmsrv-day-20260402.log");

	const fs::path first = root.path / "logs" / "tmsrv-day-20260401.log";
	REQUIRE(ReadAll(first) == "first day\n");
	REQUIRE(ReadAll(sink.Path()) == "second day\n");
}

TEST_CASE("log sink continues in a numbered file at the size cap", "[logsink]")
{
	TempDir root;
	std::time_t now = MakeTime(2026, 5, 20);

	host::LogSinkOptions options;
	options.instance = "dbsrv";
	options.directory = (root.path / "logs").string();
	options.max_file_mb = 1;

	host::LogSink sink;
	REQUIRE(sink.Open(options, nullptr, [&]() { return now; }));
	REQUIRE(fs::path(sink.Path()).filename() == "dbsrv-server-20260520.log");

	const std::string block(600 * 1024, 'x');
	REQUIRE(sink.Write(block));
	REQUIRE(sink.Write(block));

	REQUIRE(fs::path(sink.Path()).filename() == "dbsrv-server-20260520.1.log");
	REQUIRE(fs::file_size(root.path / "logs" / "dbsrv-server-20260520.log")
		== block.size() + 1);
}

TEST_CASE("log sink deletes only its own aged files", "[logsink]")
{
	TempDir root;
	const fs::path logs = root.path / "logs";
	fs::create_directories(logs);

	std::time_t now = MakeTime(2026, 6, 30);

	host::LogSinkOptions options;
	options.instance = "tmsrv";
	options.kind = host::LogSinkKind::Server;
	options.directory = logs.string();
	options.keep_days = 14;

	Touch(logs / "tmsrv-server-20260101.log", "aged");
	Touch(logs / "tmsrv-server-20260101.2.log", "aged continuation");
	Touch(logs / "tmsrv-server-20260629.log", "recent");
	Touch(logs / "tmsrv-chat-20260101.log", "other sink");
	Touch(logs / "dbsrv-server-20260101.log", "other instance");
	Touch(logs / "notes.txt", "unrelated");

	host::LogSink sink;
	REQUIRE(sink.Open(options, nullptr, [&]() { return now; }));

	REQUIRE_FALSE(fs::exists(logs / "tmsrv-server-20260101.log"));
	REQUIRE_FALSE(fs::exists(logs / "tmsrv-server-20260101.2.log"));
	REQUIRE(fs::exists(logs / "tmsrv-server-20260629.log"));
	REQUIRE(fs::exists(logs / "tmsrv-chat-20260101.log"));
	REQUIRE(fs::exists(logs / "dbsrv-server-20260101.log"));
	REQUIRE(fs::exists(logs / "notes.txt"));

	// The active file survives a prune even when the window is compressed.
	REQUIRE(sink.Write("kept"));
	options.keep_days = 1;
	REQUIRE(sink.Open(options, nullptr, [&]() { return now; }));

	const std::string active = sink.Path();
	now = MakeTime(2026, 8, 1);
	REQUIRE(sink.Prune() >= 0);
	REQUIRE(fs::exists(active));
}
