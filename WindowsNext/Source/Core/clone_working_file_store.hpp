#pragma once
#include "clone_folder_manager.hpp"
#include "clone_source_importer.hpp"

#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <system_error>
#include <functional>
#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::clone {

enum class StageFileError {
    None, InvalidPath, FolderSetupFailed, LinkOrReparsePoint,
    DestinationExists, SizeMismatch, WriteFailed, PublishFailed
};

class CloneWorkingFileStore final {
public:
    explicit CloneWorkingFileStore(CloneFolderLayout layout)
        : layout_(std::move(layout)) {}

    [[nodiscard]] StageFileError write(
        std::string_view relative_path,
        std::span<const std::byte> contents,
        std::uint64_t expected_size) const noexcept
    {
        if (CloneSourceImporter::validate_relative_path(relative_path) != ImportError::None)
            return StageFileError::InvalidPath;
        if (contents.size() != expected_size)
            return StageFileError::SizeMismatch;
        try {
            if (CloneFolderManager(layout_).ensure_created() != FolderCreateError::None)
                return StageFileError::FolderSetupFailed;

            auto destination = layout_.working_data() / std::filesystem::path(relative_path);
            destination = destination.lexically_normal();
            if (!is_within(layout_.working_data(), destination))
                return StageFileError::InvalidPath;

            auto parent = destination.parent_path();
            std::error_code ec;
            std::filesystem::create_directories(parent, ec);
            if (ec) return StageFileError::WriteFailed;
            if (!safe_directory_chain(layout_.working_data(), parent))
                return StageFileError::LinkOrReparsePoint;

            const auto existing = std::filesystem::symlink_status(destination, ec);
            if (!ec && std::filesystem::exists(existing))
                return StageFileError::DestinationExists;
            if (ec && ec != std::errc::no_such_file_or_directory)
                return StageFileError::WriteFailed;

            auto temporary = destination;
            temporary += ".mtb-partial";
            ec.clear();
            if (std::filesystem::exists(temporary, ec) || ec)
                return StageFileError::DestinationExists;

            {
                std::ofstream output(temporary, std::ios::binary | std::ios::out);
                if (!output) return StageFileError::WriteFailed;
                if (!contents.empty())
                    output.write(reinterpret_cast<const char*>(contents.data()),
                                 static_cast<std::streamsize>(contents.size()));
                output.flush();
                if (!output) {
                    output.close();
                    std::filesystem::remove(temporary, ec);
                    return StageFileError::WriteFailed;
                }
            }

            if (std::filesystem::exists(destination, ec) || ec) {
                std::filesystem::remove(temporary, ec);
                return StageFileError::DestinationExists;
            }
            std::filesystem::rename(temporary, destination, ec);
            if (ec) {
                std::filesystem::remove(temporary, ec);
                return StageFileError::PublishFailed;
            }
            return StageFileError::None;
        } catch (...) {
            return StageFileError::WriteFailed;
        }
    }

    // Stream into a private partial file and publish only after the producer
    // completes and the exact declared byte count has been written.
    [[nodiscard]] StageFileError write_stream(
        std::string_view relative_path,
        std::uint64_t expected_size,
        const std::function<bool(const std::function<bool(std::span<const std::byte>)>&)>& producer)
        const noexcept
    {
        if (CloneSourceImporter::validate_relative_path(relative_path) != ImportError::None)
            return StageFileError::InvalidPath;
        if (!producer) return StageFileError::WriteFailed;
        try {
            if (CloneFolderManager(layout_).ensure_created() != FolderCreateError::None)
                return StageFileError::FolderSetupFailed;
            const auto destination = (layout_.working_data() /
                std::filesystem::path(relative_path)).lexically_normal();
            if (!is_within(layout_.working_data(), destination))
                return StageFileError::InvalidPath;
            std::error_code ec;
            std::filesystem::create_directories(destination.parent_path(), ec);
            if (ec || !safe_directory_chain(layout_.working_data(), destination.parent_path()))
                return StageFileError::LinkOrReparsePoint;

            const auto status = std::filesystem::symlink_status(destination, ec);
            if (!ec && std::filesystem::exists(status))
                return StageFileError::DestinationExists;
            if (ec && ec != std::errc::no_such_file_or_directory)
                return StageFileError::WriteFailed;

            auto temporary = destination;
            temporary += ".mtb-stream-partial";
            ec.clear();
            const auto temp_status = std::filesystem::symlink_status(temporary, ec);
            if ((!ec && std::filesystem::exists(temp_status)) ||
                (ec && ec != std::errc::no_such_file_or_directory))
                return StageFileError::DestinationExists;

            std::ofstream output(temporary, std::ios::binary | std::ios::out);
            if (!output) return StageFileError::WriteFailed;
            std::uint64_t written = 0U;
            bool sink_failed = false;
            const auto sink = [&](std::span<const std::byte> chunk) {
                if (sink_failed || chunk.size() > expected_size - written) {
                    sink_failed = true;
                    return false;
                }
                if (!chunk.empty())
                    output.write(reinterpret_cast<const char*>(chunk.data()),
                                 static_cast<std::streamsize>(chunk.size()));
                if (!output) {
                    sink_failed = true;
                    return false;
                }
                written += static_cast<std::uint64_t>(chunk.size());
                return true;
            };
            bool produced = false;
            try { produced = producer(sink); } catch (...) { produced = false; }
            output.flush();
            const bool output_ok = static_cast<bool>(output);
            output.close();
            if (!produced || sink_failed || !output_ok || written != expected_size) {
                std::filesystem::remove(temporary, ec);
                return written != expected_size ? StageFileError::SizeMismatch
                                                : StageFileError::WriteFailed;
            }

            ec.clear();
            const auto final_status = std::filesystem::symlink_status(destination, ec);
            if ((!ec && std::filesystem::exists(final_status)) ||
                (ec && ec != std::errc::no_such_file_or_directory)) {
                std::filesystem::remove(temporary, ec);
                return StageFileError::DestinationExists;
            }
            ec.clear();
            std::filesystem::rename(temporary, destination, ec);
            if (ec) {
                std::filesystem::remove(temporary, ec);
                return StageFileError::PublishFailed;
            }
            return StageFileError::None;
        } catch (...) {
            return StageFileError::WriteFailed;
        }
    }

private:
    static bool is_within(const std::filesystem::path& base,
                          const std::filesystem::path& candidate) {
        auto b = base.lexically_normal();
        auto c = candidate.lexically_normal();
        auto bi = b.begin();
        auto ci = c.begin();
        for (; bi != b.end(); ++bi, ++ci)
            if (ci == c.end() || *bi != *ci) return false;
        return true;
    }

    static bool safe_directory_chain(const std::filesystem::path& base,
                                     const std::filesystem::path& parent) {
        std::error_code ec;
        auto relative = std::filesystem::relative(parent, base, ec);
        if (ec || relative.empty() && parent != base) return false;
        auto current = base;
        for (const auto& part : relative) {
            if (part == "." || part.empty()) continue;
            current /= part;
            const auto status = std::filesystem::symlink_status(current, ec);
            if (ec || std::filesystem::is_symlink(status) ||
                !std::filesystem::is_directory(status)) return false;
#ifdef _WIN32
            const DWORD attributes = GetFileAttributesW(current.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES ||
                (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U) return false;
#endif
        }
        return true;
    }

    CloneFolderLayout layout_;
};

} // namespace mtb::clone
