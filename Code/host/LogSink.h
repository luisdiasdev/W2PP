/*
 * Dated, self-rotating log files.
 *
 * Each server owns the handle for its diagnostics streams, so rotation and
 * retention happen in the process that writes the file instead of in an
 * external job that can only delete what it never had open. Files are named
 * `<instance>-<sink>-YYYYMMDD[.N].log` below the runtime root's log directory.
 */

#ifndef W2PP_HOST_LOGSINK_H
#define W2PP_HOST_LOGSINK_H

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <string>

namespace host
{

// The diagnostics streams a server writes. Each becomes one dated file per day.
enum class LogSinkKind
{
	Server,
	Day,
	Chat,
	Item
};

// `server`, `day`, `chat` or `item`, as it appears in the file name.
const char *LogSinkName(LogSinkKind kind);

struct LogSinkOptions
{
	// Identity of the writing process, normally the executable stem.
	std::string instance;
	LogSinkKind kind = LogSinkKind::Server;
	// Directory holding the log files, relative to the process working
	// directory (the runtime root) unless absolute.
	std::string directory = "logs";
	// A closed file older than this many days is deleted.
	std::int32_t keep_days = 14;
	// A day's file continues in a `.N` file after this many megabytes.
	std::int32_t max_file_mb = 64;
};

// Supplies the current time. Injectable so tests can cross a date boundary.
using LogClock = std::function<std::time_t()>;

std::time_t SystemClock();

class LogSink
{
public:
	LogSink() = default;
	~LogSink();

	LogSink(const LogSink &) = delete;
	LogSink &operator=(const LogSink &) = delete;

	// Opens the file for the current day, creating the directory when needed and
	// applying retention to the closed files of this instance and sink. Returns
	// false with a diagnostic when the file cannot be prepared. Calling it again
	// re-opens with new options and appends to the same day's file.
	bool Open(const LogSinkOptions &options, std::string *error,
		LogClock clock = nullptr);

	void Close();

	// Writes one line, appending a newline when the text has none. Rolls to the
	// next day's file or a `.N` continuation file when the day changed or the
	// size cap was reached. Returns false when nothing could be written.
	bool Write(const std::string &line);

	// Deletes closed files whose date is older than the retention window and
	// returns how many were removed. The active file is never deleted.
	int Prune();

	bool IsOpen() const;
	std::string Path() const;
	const LogSinkOptions &Options() const;

private:
	bool OpenCurrent(int dayKey, int sequence, std::string *error);

	LogSinkOptions options_;
	LogClock clock_;
	std::FILE *file_ = nullptr;
	std::string path_;
	int dayKey_ = 0;
	int sequence_ = 0;
	std::int64_t bytes_ = 0;
	bool open_ = false;
};

} // namespace host

#endif
