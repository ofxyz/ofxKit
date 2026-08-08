#pragma once

#include <string>

namespace ofkitty {

/// Portable form for prefs / JSON: forward slashes, strip the OF data-root
/// prefix when the path is under `bin/data`. Empty stays empty. Paths outside
/// the data root stay absolute (forward slashes) so user documents remain valid.
std::string normalizeDataPath(const std::string& path);

/// Absolute filesystem path for I/O. Relative keys go through `ofToDataPath`.
/// Legacy absolute paths that still exist on disk are returned as-is.
std::string resolveDataPath(const std::string& path);

/// True if @p path is (or resolves to) a location under the OF data root.
bool isUnderDataPath(const std::string& path);

/// Absolute data-root directory (`ofToDataPath("", true)`), trailing slash stripped,
/// forward slashes.
std::string dataRootAbsolute();

} // namespace ofkitty
