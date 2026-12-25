#pragma once
// The one "is this path inside that folder" check, shared by everything that
// opens or writes project files. ".." parts are resolved
// here; pass canonical paths so that a link inside the project cannot escape.
#include <filesystem>

namespace mtb {
inline bool path_is_within(const std::filesystem::path& candidate,
                           const std::filesystem::path& root)
{
    // Normal form first, or "Assets/../../file" would pass on its first part.
    const auto relative = candidate.lexically_normal().lexically_relative(root.lexically_normal());
    if (relative.empty() || relative.is_absolute()) return false;
    const auto first = relative.begin();
    return first != relative.end() && *first != std::filesystem::path("..");
}
}
