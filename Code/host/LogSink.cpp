#include "LogSink.h"

#include "../platform/Clock.h"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace host
{
namespace fs = std::filesystem;

namespace
{

constexpr std::int64_t kBytesPerMegabyte = 1024 * 1024;

// yyyymmdd, matching the date embedded in a log file name.
int DayKey(const platform::LocalTime &time)
{
	return time.year * 10000 + time.month * 100 + time.day;
}

std::string FileName(const LogSinkOptions &options, int dayKey, int sequence)
{
	std::string name = options.instance + "-" + LogSinkName(options.kind) + "-";

	// Fixed eight digits so the name sorts and parses as a date.
	if (dayKey < 10000000)
		name += "0";

	name += std::to_string(dayKey);

	if (sequence > 0)
		name += "." + std::to_string(sequence);

	name += ".log";
	return name;
}

// Reads the yyyymmdd from `<instance>-<sink>-YYYYMMDD[.N].log`, or 0 when the
// name does not belong to this instance and sink.
int ParseDayKey(const LogSinkOptions &options, const std::string &name)
{
	const std::string prefix = options.instance + "-" + LogSinkName(options.kind) + "-";

	if (name.size() < prefix.size() + 8 || name.compare(0, prefix.size(), prefix) != 0)
		return 0;

	std::size_t position = prefix.size();
	int dayKey = 0;

	for (int i = 0; i < 8; ++i, ++position)
	{
		const char digit = name[position];

		if (digit < '0' || digit > '9')
			return 0;

		dayKey = dayKey * 10 + (digit - '0');
	}

	const std::string rest = name.substr(position);

	if (rest == ".log")
		return dayKey;

	// A continuation file is `.N.log` with a positive, digit-only index.
	if (rest.size() < 6 || rest[0] != '.' || rest.compare(rest.size() - 4, 4, ".log") != 0)
		return 0;

	for (std::size_t i = 1; i + 4 < rest.size(); ++i)
	{
		if (rest[i] < '0' || rest[i] > '9')
			return 0;
	}

	return dayKey;
}

// Whole days from `olderKey` to `newerKey`. Noon avoids a daylight-saving shift
// turning an exact day difference into 23 or 25 hours.
int DaysBetween(int olderKey, int newerKey)
{
	if (olderKey <= 0 || newerKey <= 0)
		return 0;

	std::tm older{};
	older.tm_year = olderKey / 10000 - 1900;
	older.tm_mon = (olderKey / 100) % 100 - 1;
	older.tm_mday = olderKey % 100;
	older.tm_hour = 12;

	std::tm newer = older;
	newer.tm_year = newerKey / 10000 - 1900;
	newer.tm_mon = (newerKey / 100) % 100 - 1;
	newer.tm_mday = newerKey % 100;

	const std::time_t olderTime = std::mktime(&older);
	const std::time_t newerTime = std::mktime(&newer);

	if (olderTime == static_cast<std::time_t>(-1)
		|| newerTime == static_cast<std::time_t>(-1))
		return 0;

	return static_cast<int>((newerTime - olderTime) / (60 * 60 * 24));
}

} // namespace

const char *LogSinkName(LogSinkKind kind)
{
	switch (kind)
	{
	case LogSinkKind::Server:
		return "server";

	case LogSinkKind::Day:
		return "day";

	case LogSinkKind::Chat:
		return "chat";

	case LogSinkKind::Item:
		return "item";
	}

	return "server";
}

std::time_t SystemClock()
{
	return std::time(nullptr);
}

LogSink::~LogSink()
{
	Close();
}

bool LogSink::Open(const LogSinkOptions &options, std::string *error,
	LogClock clock)
{
	if (error != nullptr)
		error->clear();

	Close();

	if (options.instance.empty())
	{
		if (error != nullptr)
			*error = "log sink: the instance name is empty";

		return false;
	}

	if (options.keep_days < 1 || options.max_file_mb < 1)
	{
		if (error != nullptr)
			*error = "log sink: the retention policy is out of range";

		return false;
	}

	options_ = options;
	clock_ = clock != nullptr ? std::move(clock) : LogClock(SystemClock);

	const platform::LocalTime now =
		platform::LocalTimeFromTimeT(clock_());

	if (!OpenCurrent(DayKey(now), 0, error))
		return false;

	Prune();
	return true;
}

void LogSink::Close()
{
	if (file_ != nullptr)
	{
		std::fclose(file_);
		file_ = nullptr;
	}

	open_ = false;
	path_.clear();
}

bool LogSink::OpenCurrent(int dayKey, int sequence, std::string *error)
{
	std::error_code code;
	const fs::path directory =
		options_.directory.empty() ? fs::path("logs") : fs::path(options_.directory);

	fs::create_directories(directory, code);

	if (code || !fs::is_directory(directory, code))
	{
		if (error != nullptr)
			*error = "log sink: cannot create '" + directory.string() + "': "
				+ code.message();

		return false;
	}

	const fs::path path = directory / FileName(options_, dayKey, sequence);

	std::FILE *file = std::fopen(path.string().c_str(), "ab");

	if (file == nullptr)
	{
		if (error != nullptr)
			*error = "log sink: cannot open '" + path.string() + "': "
				+ std::strerror(errno);

		return false;
	}

	if (file_ != nullptr)
		std::fclose(file_);

	file_ = file;
	path_ = path.string();
	dayKey_ = dayKey;
	sequence_ = sequence;

	const std::uintmax_t size = fs::file_size(path, code);
	bytes_ = code ? 0 : static_cast<std::int64_t>(size);
	open_ = true;
	return true;
}

bool LogSink::Write(const std::string &line)
{
	if (!open_ || file_ == nullptr)
		return false;

	std::string text = line;

	if (text.empty() || text.back() != '\n')
		text += '\n';

	const platform::LocalTime now =
		platform::LocalTimeFromTimeT(clock_());
	const int today = DayKey(now);
	const std::int64_t limit =
		static_cast<std::int64_t>(options_.max_file_mb) * kBytesPerMegabyte;

	if (today != dayKey_)
	{
		// A new day starts a fresh sequence; the previous file stays closed. The
		// day boundary is also where retention runs, so a quiet server still
		// ages its history out without an external job.
		if (!OpenCurrent(today, 0, nullptr))
			return false;

		Prune();
	}
	else if (bytes_ > 0 && bytes_ + static_cast<std::int64_t>(text.size()) > limit)
	{
		if (!OpenCurrent(dayKey_, sequence_ + 1, nullptr))
			return false;
	}

	const std::size_t written = std::fwrite(text.data(), 1, text.size(), file_);

	if (written != text.size())
		return false;

	bytes_ += static_cast<std::int64_t>(written);

	// Headless operators read the log while the process runs; do not wait for
	// the stdio buffer to fill or for the process to exit.
	std::fflush(file_);
	return true;
}

int LogSink::Prune()
{
	if (!open_)
		return 0;

	std::error_code code;
	const fs::path directory = fs::path(path_).parent_path();
	const int today = DayKey(platform::LocalTimeFromTimeT(clock_()));
	int removed = 0;

	for (const fs::directory_entry &entry : fs::directory_iterator(directory, code))
	{
		if (code)
			break;

		if (!entry.is_regular_file(code))
			continue;

		const std::string name = entry.path().filename().string();

		if (entry.path().string() == path_)
			continue;

		const int dayKey = ParseDayKey(options_, name);

		if (dayKey == 0)
			continue;

		if (DaysBetween(dayKey, today) < options_.keep_days)
			continue;

		std::error_code removeCode;

		if (fs::remove(entry.path(), removeCode) && !removeCode)
			++removed;
	}

	return removed;
}

bool LogSink::IsOpen() const
{
	return open_;
}

std::string LogSink::Path() const
{
	return path_;
}

const LogSinkOptions &LogSink::Options() const
{
	return options_;
}

} // namespace host
