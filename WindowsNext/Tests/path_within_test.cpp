// The shared project-folder check (path_within.hpp).
#include "../Source/Core/path_within.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#include <string>
namespace fs = std::filesystem;

int main()
{
    using mtb::path_is_within;
    const fs::path root = fs::temp_directory_path() / "mtb_project";
    assert(path_is_within(root / "Assets" / "a.png", root));
    assert(path_is_within(root / "..hidden" / "a.png", root));       // a name, not a parent folder
    assert(path_is_within(root, root));
    assert(path_is_within(root / "a.png", root / ""));                // trailing separator
    assert(path_is_within(root / "Assets" / ".." / "a.png", root));
    assert(!path_is_within(root.parent_path(), root));
    assert(!path_is_within(root.parent_path() / "other" / "a.png", root));
    assert(!path_is_within(root.parent_path() / "mtb_project_2" / "a.png", root));  // same prefix
    assert(!path_is_within(root / "Assets" / ".." / ".." / "a.png", root));
    assert(!path_is_within("Assets/a.png", root));                   // relative against absolute
    assert(!path_is_within({}, root));

    // Relative paths are lexical only: unresolved parent prefixes cannot
    // be cancelled against unrelated components to prove containment.
    if (path_is_within("file", "../root")) return 1;
    if (path_is_within("../file", "../../root")) return 2;
    if (path_is_within("file", {}) || path_is_within({}, {})) return 3;
    if (path_is_within({}, ".")) return 4;
    if (!path_is_within("../root/Assets/a.png", "../root") ||
        !path_is_within("../../root/a.png", "../../root") ||
        !path_is_within("root/a.png", "root") ||
        !path_is_within("a.png", ".")) return 5;
    if (path_is_within("../../root/a.png", "../root") ||
        path_is_within("../other/a.png", "../root") ||
        path_is_within("root/../../file", "root")) return 6;

    // A link inside the project that points outside is caught once canonical.
    const auto base = fs::canonical(fs::temp_directory_path()) /
        ("mtb_within_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(base / "project");
    fs::create_directories(base / "outside");
    std::ofstream(base / "outside" / "secret.txt") << "x";
    std::error_code no_links;
    fs::create_directory_symlink(base / "outside", base / "project" / "link", no_links);
    if (!no_links)
        assert(!path_is_within(fs::canonical(base / "project" / "link" / "secret.txt"), base / "project"));
    std::error_code ignored;
    fs::remove_all(base, ignored);
    return 0;
}
