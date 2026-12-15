#include "../Source/Core/clone_working_file_store.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <string>
#include <array>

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
    const std::array<std::byte, 2> first{{std::byte{'a'}, std::byte{'b'}}};
    const std::array<std::byte, 3> second{{std::byte{'c'}, std::byte{'d'}, std::byte{'e'}}};
    const auto streamed = store.write_stream("nested/stream.bin", 5U,
        [&](const auto& sink) {
            return sink(first) && sink(second);
        });
    if (streamed != StageFileError::None) return 7;
    const auto stream_path = layout.working_data() / "nested/stream.bin";
    if (!std::filesystem::is_regular_file(stream_path) ||
        std::filesystem::file_size(stream_path, ec) != 5U || ec) return 8;
    if (store.write_stream("nested/stream.bin", 5U,
        [&](const auto& sink) { return sink(first); }) != StageFileError::DestinationExists) return 9;
    if (store.write_stream("nested/incomplete.bin", 5U,
        [&](const auto& sink) { return sink(first); }) != StageFileError::SizeMismatch) return 10;
    if (std::filesystem::exists(layout.working_data() / "nested/incomplete.bin")) return 11;
    std::filesystem::remove_all(root, ec);
    return ec ? 7 : 0;
}
