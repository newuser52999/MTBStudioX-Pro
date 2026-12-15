#include "../Source/Core/clone_working_file_store.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <string>

using namespace mtb::clone;
int main() {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_clone_store_" + suffix);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 1;
    const CloneFolderLayout layout(root);
    const CloneWorkingFileStore store(layout);
    const std::array<std::byte, 3> bytes{{std::byte{'a'}, std::byte{'b'}, std::byte{'c'}}};
    if (store.write("nested/data.bin", bytes, 3U) != StageFileError::None) return 2;
    if (store.write("nested/data.bin", bytes, 3U) != StageFileError::DestinationExists) return 3;
    if (store.write("../escape.bin", bytes, 3U) != StageFileError::InvalidPath) return 4;
    if (store.write("short.bin", bytes, 4U) != StageFileError::SizeMismatch) return 5;
    const auto target = layout.working_data() / "nested/data.bin";
    if (!std::filesystem::exists(target) || std::filesystem::file_size(target, ec) != 3U || ec) return 6;
    std::filesystem::remove_all(root, ec);
    return ec ? 7 : 0;
}
