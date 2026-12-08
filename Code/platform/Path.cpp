#include "Path.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#if defined(__linux__)
#include <unistd.h>
#endif

namespace platform
{
namespace fs = std::filesystem;
namespace
{

// Native, platform-specific source of the running executable path. Returns an
// empty string when the platform cannot report it, so the existing boot
// failure path applies.
std::string NativeExecutablePath()
{
#if defined(_WIN32)
	const char *programPath = _pgmptr;

	if (programPath == nullptr || programPath[0] == '\0')
		return {};

	return programPath;
#elif defined(__linux__)
	std::vector<char> buffer(256);

	for (;;)
	{
		const ssize_t length =
			::readlink("/proc/self/exe", buffer.data(), buffer.size());

		if (length < 0)
			return {};

		if (static_cast<std::size_t>(length) < buffer.size())
			return std::string(buffer.data(), static_cast<std::size_t>(length));

		buffer.resize(buffer.size() * 2);
	}
#else
	return {};
#endif
}

} // namespace

namespace
{

// The runtime root resolved once at startup. Kept in this module so every
// caller forms root-relative paths the same way instead of re-deriving it.
std::string g_root;

// Absolute, lexically normalized form of a directory string. Returns an empty
// string when the path cannot be made absolute.
std::string AbsoluteDirectory(const std::string &directory)
{
	std::error_code ec;
	const fs::path absolute = fs::absolute(fs::path(directory), ec);

	if (ec)
		return {};

	return absolute.lexically_normal().string();
}

} // namespace

std::string ExecutablePath()
{
	const std::string programPath = NativeExecutablePath();

	if (programPath.empty())
		return {};

	std::error_code ec;
	const fs::path absolute = fs::absolute(fs::path(programPath), ec);

	if (ec)
		return fs::path(programPath).string();

	return absolute.lexically_normal().string();
}

std::string ExecutableDirectory()
{
	const std::string path = ExecutablePath();

	if (path.empty())
		return {};

	return fs::path(path).parent_path().string();
}

std::string ExecutableFileName()
{
	const std::string path = ExecutablePath();

	if (path.empty())
		return {};

	return fs::path(path).filename().string();
}

bool SetWorkingDirectoryToExecutable()
{
	const std::string path = ExecutablePath();

	if (path.empty())
		return false;

	const fs::path directory = fs::path(path).parent_path();

	if (directory.empty())
		return false;

	std::error_code ec;
	fs::current_path(directory, ec);
	return !ec;
}

RootResult ResolveRoot(const std::string &optionRoot)
{
	RootResult result;

	if (!optionRoot.empty())
	{
		result.root = AbsoluteDirectory(optionRoot);
		result.source = "option";
	}
	else
	{
		const char *environment = std::getenv(kRootEnvironmentVariable);

		if (environment != nullptr && environment[0] != '\0')
		{
			result.root = AbsoluteDirectory(environment);
			result.source = "environment";
		}
		else
		{
			const std::string executableDirectory = ExecutableDirectory();

			if (executableDirectory.empty())
			{
				result.error = std::string("cannot resolve the runtime root: the ") +
					"running executable's directory is unavailable";
				return result;
			}

			const fs::path parent =
				fs::path(executableDirectory).parent_path();

			if (parent.empty())
			{
				result.error = std::string("cannot resolve the runtime root: the ") +
					"executable has no parent directory (" +
					executableDirectory + ")";
				return result;
			}

			result.root = parent.lexically_normal().string();
			result.source = "derived";
		}
	}

	if (result.root.empty())
	{
		result.error = std::string("cannot resolve the runtime root from ") +
			result.source + " '" + optionRoot + "'";
		result.source.clear();
	}

	return result;
}

std::string SetWorkingDirectoryTo(const std::string &root)
{
	if (root.empty())
		return "the runtime root is empty";

	std::error_code ec;
	fs::current_path(root, ec);

	if (ec)
		return "cannot use runtime root '" + root + "': " + ec.message();

	return {};
}

void SetCurrentRoot(const std::string &root)
{
	g_root = root;
}

std::string CurrentRoot()
{
	return g_root;
}

std::string RootPath(const std::string &name)
{
	if (g_root.empty() || name.empty())
		return name;

	const fs::path path(name);

	if (path.is_absolute())
		return name;

	return (fs::path(g_root) / path).string();
}

} // namespace platform
