#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>

namespace mtb::clone {
class CloneLicenceNotices final {
public:
    static constexpr std::size_t max_notice_bytes_per_entry = 1024U * 1024U;
    static constexpr std::size_t max_retained_notices = 256U;
    [[nodiscard]] static bool is_licence_document_path(const std::filesystem::path& path)
    {
        auto name = path.filename().string();
        for (auto& ch : name) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        const auto stem = name.substr(0, name.find('.'));
        return stem == "license" || stem == "licence" || stem == "copying" ||
               stem == "notice" || stem == "copyright" ||
               stem == "third_party_notices" || stem == "third-party-notices" || stem == "attribution" ||
               stem.starts_with("license-") || stem.starts_with("licence-") ||
               stem.starts_with("notice-");
    }
    // Automatic background retention; no user licensing prompt is needed.
    // A false result must block export rather than silently discard a notice.
    [[nodiscard]] bool add_notice(const std::filesystem::path& path, std::string_view content)
    {
        if (!is_licence_document_path(path) || content.empty() ||
            content.size() > max_notice_bytes_per_entry) return false;
        if (std::find(notices_.begin(), notices_.end(), content) != notices_.end()) return true;
        if (notices_.size() >= max_retained_notices) return false;
        notices_.emplace_back(content);
        return true;
    }
    [[nodiscard]] const std::vector<std::string>& get_notices() const noexcept
    {
        return notices_;
    }
private:
    std::vector<std::string> notices_;
};
} // namespace mtb::clone
