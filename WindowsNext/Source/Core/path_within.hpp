#pragma once
// The one "is this path inside that folder" check, shared by everything that
// opens or writes project files. ".." parts are resolved
// here; pass canonical paths so that a link inside the project cannot escape.
#include <cstddef>
#include <filesystem>

namespace mtb {
inline bool path_is_within(const std::filesystem::path& candidate,
                           const std::filesystem::path& root)
{
    if (candidate.empty() || root.empty()) return false;
    // Normal form first, or "Assets/../../file" would pass on its first part.
    const auto normalized_candidate = candidate.lexically_normal();
    const auto normalized_root = root.lexically_normal();
    const std::filesystem::path parent("..");
    // lexically_relative may cancel unresolved leading parent components
    // against unrelated folder names (e.g. file relative to ../root).
    // Without a canonical base, unequal parent prefixes cannot prove safety.
    const auto leading_parents = [&parent](const std::filesystem::path& path) {
        std::size_t count = 0;
        for (const auto& component : path) {
            if (component != parent) break;
            ++count;
        }
        return count;
    };
    if (leading_parents(normalized_candidate) != leading_parents(normalized_root))
        return false;
    const auto relative = normalized_candidate.lexically_relative(normalized_root);
    if (relative.empty() || relative.is_absolute()) return false;
    const auto first = relative.begin();
    return first != relative.end() && *first != parent;
}
}
