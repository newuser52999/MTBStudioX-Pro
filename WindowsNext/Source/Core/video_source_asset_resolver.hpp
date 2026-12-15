#pragma once

#include "sim_make_asset_catalog.hpp"

#include <filesystem>
#include <string>
#include <system_error>

namespace mtb::media {

enum class VideoSourceStatus {
    Resolved,
    Missing,
    InvalidAsset,
    AssetNotImported,
    InvalidPath,
    OutsideProject,
    NotRegularFile
};

struct VideoSourceResolution {
    VideoSourceStatus status = VideoSourceStatus::InvalidAsset;
    std::filesystem::path absolute_path;
    std::string relative_path;
    explicit operator bool() const noexcept
    { return status == VideoSourceStatus::Resolved; }
};

class VideoSourceAssetResolver final {
    std::filesystem::path project_root_;

    static bool is_within(const std::filesystem::path& file,
                          const std::filesystem::path& root)
    {
        const auto relative = file.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) return false;
        const auto first = relative.begin();
        return first != relative.end() &&
               *first != std::filesystem::path("..");
    }

    bool resolve_relative(const std::string& relative,
                          VideoSourceResolution& result) const
    {
        if (relative.empty() || relative.size() > 512U) {
            result.status = VideoSourceStatus::InvalidPath;
            return false;
        }
        try {
            const auto supplied = std::filesystem::u8path(relative);
            if (supplied.is_absolute() || supplied.has_root_name() ||
                supplied.has_root_directory()) {
                result.status = VideoSourceStatus::InvalidPath;
                return false;
            }
            const auto candidate = project_root_ / supplied;
            if (!std::filesystem::exists(candidate)) {
                result.status = VideoSourceStatus::Missing;
                return false;
            }
            const auto canonical = std::filesystem::canonical(candidate);
            if (!is_within(canonical, project_root_)) {
                result.status = VideoSourceStatus::OutsideProject;
                return false;
            }
            if (!std::filesystem::is_regular_file(canonical)) {
                result.status = VideoSourceStatus::NotRegularFile;
                return false;
            }
            result.status = VideoSourceStatus::Resolved;
            result.absolute_path = canonical;
            result.relative_path = std::filesystem::relative(
                canonical, project_root_).generic_string();
            return true;
        } catch (const std::filesystem::filesystem_error&) {
            result.status = VideoSourceStatus::InvalidPath;
            return false;
        }
    }

public:
    explicit VideoSourceAssetResolver(
        const std::filesystem::path& project_root)
    {
        if (project_root.empty() || !project_root.is_absolute()) return;
        try {
            project_root_ = std::filesystem::canonical(project_root);
            if (!std::filesystem::is_directory(project_root_))
                project_root_.clear();
        } catch (...) {
            project_root_.clear();
        }
    }

    bool ready() const noexcept { return !project_root_.empty(); }
    const std::filesystem::path& project_root() const noexcept
    { return project_root_; }

    VideoSourceResolution resolve(
        const mtb::sim_make::AssetCatalog& assets,
        std::uint64_t asset_id) const
    {
        VideoSourceResolution result;
        if (!ready()) {
            result.status = VideoSourceStatus::InvalidPath;
            return result;
        }
        const auto* asset = assets.find(asset_id);
        if (!asset || asset->kind != mtb::sim_make::AssetKind::Video) {
            result.status = VideoSourceStatus::InvalidAsset;
            return result;
        }
        if (asset->state != mtb::sim_make::AssetState::Imported) {
            result.status = VideoSourceStatus::AssetNotImported;
            return result;
        }
        resolve_relative(asset->relative_source, result);
        return result;
    }

    // Reconnect only to a file inside this project's root. Asset identity,
    // source timestamps and content hash are preserved; no hash is fabricated.
    bool reconnect(mtb::sim_make::AssetCatalog& assets,
                   std::uint64_t asset_id,
                   const std::filesystem::path& relocated_file) const
    {
        if (!ready() || relocated_file.empty() ||
            !relocated_file.is_absolute()) return false;
        const auto* asset = assets.find(asset_id);
        if (!asset || asset->kind != mtb::sim_make::AssetKind::Video ||
            asset->state != mtb::sim_make::AssetState::Imported)
            return false;
        try {
            const auto canonical = std::filesystem::canonical(relocated_file);
            if (!is_within(canonical, project_root_) ||
                !std::filesystem::is_regular_file(canonical)) return false;
            const auto relative = std::filesystem::relative(
                canonical, project_root_).generic_string();
            return assets.rename(asset_id, asset->logical_name, relative);
        } catch (...) {
            return false;
        }
    }
};

} // namespace mtb::media
