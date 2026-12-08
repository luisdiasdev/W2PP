#ifndef _PLATFORM_PATH_H_
#define _PLATFORM_PATH_H_

#include <string>

namespace platform
{

// Environment variable that overrides the derived runtime root.
constexpr const char *kRootEnvironmentVariable = "W2PP_ROOT";

// Absolute path of the running executable, or an empty string when it cannot
// be determined.
std::string ExecutablePath();

// File name of the running executable (no directory), or an empty string.
std::string ExecutableFileName();

// Directory that contains the running executable, or an empty string.
std::string ExecutableDirectory();

// Sets the process working directory to the executable's directory. Kept for
// the legacy helper that predates the runtime root; new code uses
// SetWorkingDirectoryTo(ResolveRoot(...)) instead.
bool SetWorkingDirectoryToExecutable();

// Result of resolving the runtime root: the directory the process treats as
// the tree root, where it came from ("option", "environment" or "derived") and
// a diagnostic when nothing could be resolved.
struct RootResult
{
	std::string root;
	std::string source;
	std::string error;
};

// Resolves the runtime root. The explicit option wins, then the W2PP_ROOT
// environment variable, then the parent directory of the executable's
// directory, because the installed layout places the executables in <root>/bin.
// The returned root is absolute and normalized; `error` is filled instead when
// no root can be resolved.
RootResult ResolveRoot(const std::string &optionRoot);

// Changes the process working directory to `root`. Returns an empty string on
// success and a diagnostic naming the directory otherwise.
std::string SetWorkingDirectoryTo(const std::string &root);

// Remembers the runtime root resolved at startup, so modules can form
// root-relative paths without deriving the root again. Empty before it is set.
void SetCurrentRoot(const std::string &root);
std::string CurrentRoot();

// Joins `name` onto the current runtime root. An already absolute `name` and a
// name joined before the root is known are returned unchanged.
std::string RootPath(const std::string &name);

} // namespace platform

#endif
