#include "OfDataPath.h"

#include "ofFileUtils.h"
#include "ofUtils.h"

#include <algorithm>
#include <cctype>

namespace ofkitty {
namespace {

std::string forwardSlashes(std::string p)
{
    std::replace(p.begin(), p.end(), '\\', '/');
    return p;
}

bool startsWithInsensitive(const std::string& s, const std::string& prefix)
{
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        const char a = (char)std::tolower((unsigned char)s[i]);
        const char b = (char)std::tolower((unsigned char)prefix[i]);
        if (a != b) return false;
    }
    return true;
}

bool looksAbsolute(const std::string& path, const std::string& forward)
{
    if (ofFilePath::isAbsolute(path)) return true;
    // Windows drive letter even when ofFilePath disagrees on separators.
    return forward.size() >= 2 && forward[1] == ':';
}

std::string stripLeadingDotSlash(std::string p)
{
    while (p.size() >= 2 && p[0] == '.' && p[1] == '/')
        p.erase(0, 2);
    while (!p.empty() && p.front() == '/')
        p.erase(p.begin());
    return p;
}

} // namespace

std::string dataRootAbsolute()
{
    std::string dataNorm = forwardSlashes(
        ofFilePath::getAbsolutePath(ofToDataPath("", true), false));
    while (!dataNorm.empty() && dataNorm.back() == '/')
        dataNorm.pop_back();
    return dataNorm;
}

std::string normalizeDataPath(const std::string& path)
{
    if (path.empty()) return {};

    std::string p = forwardSlashes(path);

    if (looksAbsolute(path, p)) {
        const std::string absNorm = forwardSlashes(
            ofFilePath::getAbsolutePath(path, false));
        const std::string dataNorm = dataRootAbsolute();
        if (!dataNorm.empty() && startsWithInsensitive(absNorm, dataNorm)) {
            p = absNorm.substr(dataNorm.size());
            return stripLeadingDotSlash(p);
        }
        return absNorm;
    }

    return stripLeadingDotSlash(p);
}

std::string resolveDataPath(const std::string& path)
{
    if (path.empty()) return {};

    if (ofFilePath::isAbsolute(path) && ofFile::doesFileExist(path))
        return ofFilePath::getAbsolutePath(path, false);

    const std::string norm = normalizeDataPath(path);
    if (norm.empty()) return {};

    // Outside data root — already absolute after normalize.
    const std::string forward = forwardSlashes(norm);
    if (looksAbsolute(norm, forward))
        return ofFilePath::getAbsolutePath(norm, false);

    return ofToDataPath(norm, true);
}

bool isUnderDataPath(const std::string& path)
{
    if (path.empty()) return false;

    const std::string dataNorm = dataRootAbsolute();
    if (dataNorm.empty()) return false;

    // Relative keys are always treated as under data.
    const std::string forward = forwardSlashes(path);
    if (!looksAbsolute(path, forward))
        return true;

    const std::string absNorm = forwardSlashes(
        ofFilePath::getAbsolutePath(path, false));
    if (startsWithInsensitive(absNorm, dataNorm))
        return true;

    // Also accept "exists under data after resolve" for mixed forms.
    const std::string resolved = forwardSlashes(resolveDataPath(path));
    return startsWithInsensitive(resolved, dataNorm);
}

} // namespace ofkitty
