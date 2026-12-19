#include "../Source/Core/clone_source_scanner.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace mtb::clone;
int main() {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_clone_scan_" + suffix);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 1;
    std::filesystem::create_directory(root / "assets", ec);
    if (ec) return 2;
    { std::ofstream out(root / "assets/model.obj", std::ios::binary); out << "mesh"; }
    const auto result = CloneSourceScanner{}.scan(root);
    if (!result || result.candidates.size() != 1U ||
        result.candidates[0].relative_path != "assets/model.obj" ||
        result.candidates[0].size_bytes != 4U ||
        !result.candidates[0].user_authorised) return 3;
    const auto limited = CloneSourceScanner{}.scan(root, ImportPolicy{0U, 10U, 10U, true, true});
    if (limited.error != ImportError::TooManyFiles) return 4;
    std::filesystem::remove_all(root, ec);
    return ec ? 5 : 0;
}
