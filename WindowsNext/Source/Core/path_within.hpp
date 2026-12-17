#pragma once
// The one "is this path inside that folder" check, shared by everything that
// opens or writes project files. ".." parts are resolved
// here; pass canonical paths so that a link inside the project cannot escape.
#include <filesystem>
#include <system_error>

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

// Stricter, for files that must not be reached through a link at all: file is
// inside root and no part of the way from root to file is a link. Pass both in
// normal form.
inline bool no_links_between(const std::filesystem::path& root,
                             const std::filesystem::path& file)
{
    const auto relative = file.lexically_relative(root);
    if (relative.empty() || relative.is_absolute()) return false;
    std::error_code error;
    auto current = root;
    for (const auto& part : relative) {
        if (part == ".." || part == ".") return false;
        current /= part;
        const auto status = std::filesystem::symlink_status(current, error);
        if (error || std::filesystem::is_symlink(status)) return false;
    }
    return true;
}
}
