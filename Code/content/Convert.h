/*
 * Legacy content converter, verifier and linter.
 */

#ifndef W2PP_CONTENT_CONVERT_H
#define W2PP_CONTENT_CONVERT_H

#include "Types.h"

#include <string>
#include <vector>

namespace content
{

struct RecordReport
{
	std::string file;
	std::string record;
	std::string status;   // mapped, defaulted or rejected
	std::string message;
};

struct ConvertResult
{
	bool ok = false;
	Snapshot snapshot;
	std::vector<RecordReport> reports;
	int mapped = 0;
	int defaulted = 0;
	int rejected = 0;
	std::string error;
};

// Reads the legacy tree rooted at `sourceRoot` (the directory holding
// ItemEffect.h, Guilds.txt, InitItem.csv and Settings/) and returns the
// equivalent normalized snapshot. The source is never modified.
bool ConvertLegacy(const std::string &sourceRoot, ConvertResult *result);

// Writes the snapshot as manifest + packs below `root`. Refuses to overwrite
// any existing output file unless `overwrite` is true.
bool WritePackSet(const Snapshot &snapshot, const std::string &root,
	bool overwrite, std::string *error);

// Re-converts the legacy tree and compares the effective pack fields.
bool VerifyPackSet(const std::string &sourceRoot, const std::string &packRoot,
	std::string *error);

// Loads the pack set with range, duplicate and referential checks.
// Non-fatal findings, such as a merchant mob name absent from the mobs pack,
// are appended to `warnings` when it is not null.
bool LintPackSet(const std::string &packRoot, std::string *error,
	std::vector<std::string> *warnings = nullptr);

} // namespace content

#endif
