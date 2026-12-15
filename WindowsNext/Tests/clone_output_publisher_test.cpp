#include "../Source/Core/clone_output_publisher.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace mtb::clone;
int main() {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_clone_publish_" + suffix);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 1;
    const CloneFolderLayout layout(root);
    if (CloneFolderManager(layout).ensure_created() != FolderCreateError::None) return 2;
    const auto staged = layout.working_data() / "assets/model.bin";
    std::filesystem::create_directories(staged.parent_path(), ec);
    if (ec) return 3;
    { std::ofstream out(staged, std::ios::binary); out << "data"; }
    CloneOutputPublisher publisher(layout);
    if (publisher.publish("assets/model.bin", 4U) != PublishError::None) return 4;
    const auto output = layout.new_clone() / "assets/model.bin";
    if (!std::filesystem::is_regular_file(output) ||
        std::filesystem::file_size(output, ec) != 4U || ec) return 5;
    if (publisher.publish("assets/model.bin", 4U) != PublishError::DestinationExists) return 6;
    if (publisher.publish("../escape.bin", 4U) != PublishError::InvalidPath) return 7;
    if (publisher.publish("assets/model.bin", 3U) != PublishError::SizeMismatch) return 8;
    std::filesystem::remove_all(root, ec);
    return ec ? 9 : 0;
}
