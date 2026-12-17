#pragma once
#include "clone_folder_manager.hpp"
#include "clone_source_importer.hpp"

#include <filesystem>
#include <system_error>

namespace mtb::clone {

enum class PublishError {
    None, InvalidPath, FolderSetupFailed, SourceMissing,
    SourceNotRegular, LinkOrReparsePoint, DestinationExists,
    CopyFailed, SizeMismatch
};

class CloneOutputPublisher final {
public:
    explicit CloneOutputPublisher(CloneFolderLayout layout)
        : layout_(std::move(layout)) {}

    // Publishes one completed working file. Existing output is never replaced.
    // Call only after content validation has succeeded.
    [[nodiscard]] PublishError publish(
        std::string_view relative_path,
        std::uint64_t expected_size) const noexcept
    {
        if (CloneSourceImporter::validate_relative_path(relative_path) != ImportError::None)
            return PublishError::InvalidPath;
        try {
            if (CloneFolderManager(layout_).ensure_created() != FolderCreateError::None)
                return PublishError::FolderSetupFailed;

            const auto source = (layout_.working_data() /
                std::filesystem::path(relative_path)).lexically_normal();
            const auto destination = (layout_.new_clone() /
                std::filesystem::path(relative_path)).lexically_normal();
            if (!within(layout_.working_data(), source) ||
                !within(layout_.new_clone(), destination))
                return PublishError::InvalidPath;

            if (!safe_parents(layout_.working_data(), source.parent_path()) ||
                !safe_parents(layout_.new_clone(), destination.parent_path(), true))
                return PublishError::LinkOrReparsePoint;

            std::error_code ec;
            const auto source_status = std::filesystem::symlink_status(source, ec);
            if (ec || !std::filesystem::exists(source_status))
                return PublishError::SourceMissing;
            if (std::filesystem::is_symlink(source_status))
                return PublishError::LinkOrReparsePoint;
            if (!std::filesystem::is_regular_file(source_status))
                return PublishError::SourceNotRegular;
#ifdef _WIN32
            if (has_reparse_attribute(source))
                return PublishError::LinkOrReparsePoint;
#endif
            const auto actual_size = std::filesystem::file_size(source, ec);
            if (ec) return PublishError::SourceMissing;
            if (actual_size != expected_size) return PublishError::SizeMismatch;

            std::filesystem::create_directories(destination.parent_path(), ec);
            if (ec || !safe_parents(layout_.new_clone(), destination.parent_path()))
                return PublishError::LinkOrReparsePoint;

            ec.clear();
            const auto dest_status = std::filesystem::symlink_status(destination, ec);
            if (!ec && std::filesystem::exists(dest_status))
                return PublishError::DestinationExists;
            if (ec && ec != std::errc::no_such_file_or_directory)
                return PublishError::CopyFailed;

            ec.clear();
            if (!std::filesystem::copy_file(
                    source, destination, std::filesystem::copy_options::none, ec)) {
                if (ec == std::errc::file_exists)
                    return PublishError::DestinationExists;
                return PublishError::CopyFailed;
            }
            return PublishError::None;
        } catch (...) {
            return PublishError::CopyFailed;
        }
    }

private:
    static bool within(const std::filesystem::path& base,
                       const std::filesystem::path& path) {
        auto b = base.lexically_normal();
        auto p = path.lexically_normal();
        auto bi = b.begin();
        auto pi = p.begin();
        for (; bi != b.end(); ++bi, ++pi)
            if (pi == p.end() || *bi != *pi) return false;
        return true;
    }

    static bool safe_parents(const std::filesystem::path& base,
                             const std::filesystem::path& parent,
                             bool may_be_missing = false) {
        std::error_code ec;
        const auto relative = std::filesystem::relative(parent, base, ec);
        if (ec) return false;
        auto current = base;
        for (const auto& part : relative) {
            if (part == "." || part.empty()) continue;
            current /= part;
            const auto status = std::filesystem::symlink_status(current, ec);
            // A folder that is not there yet cannot be a link. It is created
            // next, and the whole chain is then checked again.
            if (may_be_missing &&
                status.type() == std::filesystem::file_type::not_found) return true;
            if (ec || std::filesystem::is_symlink(status) ||
                !std::filesystem::is_directory(status)) return false;
#ifdef _WIN32
            if (has_reparse_attribute(current)) return false;
#endif
        }
        return true;
    }

#ifdef _WIN32
    static bool has_reparse_attribute(const std::filesystem::path& path) noexcept {
        const DWORD attributes = GetFileAttributesW(path.c_str());
        return attributes == INVALID_FILE_ATTRIBUTES ||
               (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U;
    }
#endif

    CloneFolderLayout layout_;
};

} // namespace mtb::clone
