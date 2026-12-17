#pragma once
#include "clone_folder_layout.hpp"

#include <array>
#include <filesystem>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::clone {

enum class FolderCreateError {
    None, InvalidProjectRoot, FilesystemFailure, LinkOrReparsePoint
};

class CloneFolderManager final {
public:
    explicit CloneFolderManager(CloneFolderLayout layout) : layout_(std::move(layout)) {}

    [[nodiscard]] FolderCreateError ensure_created() const noexcept {
        try {
            const auto project = layout_.source_data().parent_path().parent_path();
            if (project.empty() || !project.is_absolute())
                return FolderCreateError::InvalidProjectRoot;
            if (!safe_existing_directory_chain(project))
                return FolderCreateError::LinkOrReparsePoint;

            const std::array<std::filesystem::path, 5> directories{{
                layout_.source_data().parent_path(),
                layout_.source_data(),
                layout_.working_data(),
                layout_.new_clone(),
                layout_.reports()
            }};
            for (const auto& directory : directories) {
                if (!create_one_directory(directory))
                    return last_error_;
            }
            return FolderCreateError::None;
        } catch (...) {
            return FolderCreateError::FilesystemFailure;
        }
    }

private:
    static bool is_link_or_reparse(const std::filesystem::path& path) noexcept {
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(path, ec);
        if (ec || std::filesystem::is_symlink(status))
            return true;
#ifdef _WIN32
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
            return true;
        return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U;
#else
        return false;
#endif
    }

    static bool safe_existing_directory_chain(const std::filesystem::path& path) noexcept {
        std::filesystem::path current = path.root_path();
        for (const auto& part : path.relative_path()) {
            current /= part;
            std::error_code ec;
            const auto status = std::filesystem::symlink_status(current, ec);
            if (ec || !std::filesystem::exists(status) ||
                !std::filesystem::is_directory(status) ||
                is_link_or_reparse(current))
                return false;
        }
        return true;
    }

    bool create_one_directory(const std::filesystem::path& path) const noexcept {
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(path, ec);
        if (!ec && std::filesystem::exists(status)) {
            if (!std::filesystem::is_directory(status) || is_link_or_reparse(path)) {
                last_error_ = FolderCreateError::LinkOrReparsePoint;
                return false;
            }
            return true;
        }
        if (ec && ec != std::errc::no_such_file_or_directory) {
            last_error_ = FolderCreateError::FilesystemFailure;
            return false;
        }
        ec.clear();
        if (!std::filesystem::create_directory(path, ec) || ec) {
            last_error_ = FolderCreateError::FilesystemFailure;
            return false;
        }
        if (is_link_or_reparse(path)) {
            last_error_ = FolderCreateError::LinkOrReparsePoint;
            return false;
        }
        return true;
    }

    CloneFolderLayout layout_;
    mutable FolderCreateError last_error_ = FolderCreateError::FilesystemFailure;
};

} // namespace mtb::clone
