/*
 * Content manifest parsing and validation.
 */

#ifndef W2PP_CONTENT_MANIFEST_H
#define W2PP_CONTENT_MANIFEST_H

#include "Types.h"

#include <string>

namespace content
{

// Parses `content_version` and the fixed-order `[[pack]]` entries. Unknown
// keys, unknown pack ids, duplicate pack ids and malformed hashes are errors.
bool ParseManifestText(const std::string &text, const std::string &file,
	Snapshot *snapshot, Diagnostic *diagnostic);

// Reads and parses a manifest file. The error is diagnostics.Text().
bool LoadManifest(const std::string &path, Snapshot *snapshot,
	Diagnostic *diagnostic);

// Resolves a path against a root directory. Absolute paths are kept.
std::string ResolvePath(const std::string &root, const std::string &path);

} // namespace content

#endif
