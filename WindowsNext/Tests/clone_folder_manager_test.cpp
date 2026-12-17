#include "../Source/Core/clone_folder_manager.hpp"

#include <chrono>
#include <filesystem>
#include <string>\n#include <fstream>

using namespace mtb::clone;

int main() {
    const auto unique = std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_clone_test_" + unique);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 1;

    const CloneFolderLayout layout(root);
    const CloneFolderManager manager(layout);
    if (manager.ensure_created() != FolderCreateError::None) return 2;
    if (!std::filesystem::is_directory(layout.source_data()) ||
        !std::filesystem::is_directory(layout.working_data()) ||
        !std::filesystem::is_directory(layout.new_clone()) ||
        !std::filesystem::is_directory(layout.reports())) return 3;
    if (manager.ensure_created() != FolderCreateError::None) return 4;

    const auto protected_file = layout.source_data() / "original.txt";
    { std::ofstream output(protected_file); output << "keep"; }
    if (!std::filesystem::exists(protected_file)) return 5;

    std::filesystem::remove_all(root, ec);
    if (ec) return 6;
    return 0;
}
