/*
 * Manifest-driven pack loader.
 */

#ifndef W2PP_CONTENT_LOADER_H
#define W2PP_CONTENT_LOADER_H

#include "Types.h"

#include <string>

namespace content
{

// Loads the manifest at `manifestPath` and every pack the process requires.
// `root` is the content root used to resolve relative pack file names. The
// snapshot is only replaced when every required pack validated.
bool LoadSnapshot(const std::string &root, const std::string &manifestPath,
	Process process, bool verifyHashes, Snapshot *snapshot,
	Diagnostic *diagnostic);

// Loads every pack listed in the manifest regardless of process. Used by the
// converter's verify and lint commands.
bool LoadSnapshotForAll(const std::string &root,
	const std::string &manifestPath, bool verifyHashes, Snapshot *snapshot,
	Diagnostic *diagnostic);

// Reloads one pack from an existing manifest entry into `snapshot`. Used by the
// guild-name reload path. The caller swaps the result into its own snapshot
// only after this returns true.
bool LoadSinglePack(const std::string &root, const ManifestEntry &entry,
	bool verifyHashes, Snapshot *snapshot, Diagnostic *diagnostic);

} // namespace content

#endif
