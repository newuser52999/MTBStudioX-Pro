#include "../Source/Core/clone_filesystem_source_reader.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace mtb::clone;
int main() {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_clone_reader_" + suffix);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 1;
    std::filesystem::create_directory(root / "media", ec);
    if (ec) return 2;
    { std::ofstream out(root / "media/voice.wav", std::ios::binary); out << "audio"; }
    FilesystemCloneSourceReader reader(root, 1024U);
    std::vector<std::byte> bytes;
    if (!reader({"media/voice.wav", 5U, true, false}, bytes) || bytes.size() != 5U) return 3;
    if (reader({"media/voice.wav", 4U, true, false}, bytes)) return 4;
    if (reader({"../escape.wav", 5U, true, false}, bytes)) return 5;
    if (reader({"media/voice.wav", 5U, false, false}, bytes)) return 6;
    if (reader({"media/voice.wav", 5U, true, true}, bytes)) return 7;
    std::filesystem::remove_all(root, ec);
    return ec ? 8 : 0;
}
