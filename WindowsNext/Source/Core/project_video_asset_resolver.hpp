#pragma once

#include "sim_make_asset_catalog.hpp"

#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>

namespace mtb::media {

// Resolves an imported project video asset ID to a local file for the
// Media Foundation sink. It never accepts arbitrary caller-supplied paths.
class ProjectVideoAssetResolver final {
    std::filesystem::path root_;
    const sim_make::AssetCatalog* catalog_ = nullptr;
    sim_make::EngineId engine_ = sim_make::EngineId::Fighting;
    std::uintmax_t max_file_bytes_ = 20ULL * 1024ULL * 1024ULL * 1024ULL;

    static bool within_root(const std::filesystem::path& file,
                            const std::filesystem::path& root)
    {
        const auto relative = file.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) return false;
        const auto first = relative.begin();
        return first != relative.end() &&
               *first != std::filesystem::path("..");
    }

    static bool supported_extension(const std::filesystem::path& path)
    {
        auto extension = path.extension().string();
        for (auto& ch : extension) {
            ch = static_cast<char>(
                std::tolower(static_cast<unsigned char>(ch)));
        }
        return extension == ".mp4" || extension == ".m4v" ||
               extension == ".mov" || extension == ".wmv" ||
               extension == ".avi";
    }

public:
    ProjectVideoAssetResolver(
        const std::filesystem::path& project_root,
        const sim_make::AssetCatalog& catalog,
        sim_make::EngineId engine,
        std::uintmax_t max_file_bytes = 20ULL * 1024ULL * 1024ULL * 1024ULL)
        : catalog_(&catalog), engine_(engine),
          max_file_bytes_(max_file_bytes)
    {
        if (project_root.empty() || !project_root.is_absolute() ||
            max_file_bytes_ == 0U) return;
        try {
            root_ = std::filesystem::weakly_canonical(project_root);
        } catch (...) {
            root_.clear();
        }
    }

    bool ready() const noexcept
    {
        return !root_.empty() && catalog_ != nullptr &&
               max_file_bytes_ != 0U;
    }

    std::filesystem::path resolve(std::uint64_t asset_id) const noexcept
    {
        namespace fs = std::filesystem;
        if (!ready() || asset_id == 0U) return {};
        const auto* asset = catalog_->find(asset_id);
        if (!asset || asset->engine != engine_ ||
            (asset->kind != sim_make::AssetKind::Background &&
             !sim_make::holds_video(asset->kind)) ||
            asset->state != sim_make::AssetState::Imported ||
            asset->relative_source.empty()) return {};
        try {
            const fs::path relative = fs::u8path(asset->relative_source);
            if (relative.is_absolute() || relative.has_root_name() ||
                relative.has_root_directory() ||
                !supported_extension(relative)) return {};
            const auto canonical = fs::canonical(root_ / relative);
            if (!within_root(canonical, root_) ||
                !fs::is_regular_file(canonical)) return {};
            const auto size = fs::file_size(canonical);
            if (size == 0U || size > max_file_bytes_) return {};
            return canonical;
        } catch (...) {
            return {};
        }
    }
};

} // namespace mtb::media
