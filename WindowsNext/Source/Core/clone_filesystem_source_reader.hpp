#pragma once
#include "clone_source_importer.hpp"

#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::clone {

// Reads only regular, authorised files beneath a caller-selected source root.
// ImportCandidate::size_bytes is checked before allocation and after reading.
class FilesystemCloneSourceReader final {
public:
    explicit FilesystemCloneSourceReader(std::filesystem::path source_root,
        std::uint64_t maximum_file_bytes = 2ULL * 1024ULL * 1024ULL * 1024ULL)
        : root_(std::move(source_root).lexically_normal()),
          maximum_file_bytes_(maximum_file_bytes) {}

    [[nodiscard]] bool operator()(
        const ImportCandidate& candidate,
        std::vector<std::byte>& output) const noexcept
    {
        output.clear();
        if (!candidate.user_authorised || candidate.symbolic_link ||
            CloneSourceImporter::validate_relative_path(candidate.relative_path) != ImportError::None ||
            candidate.size_bytes > maximum_file_bytes_ ||
            candidate.size_bytes > static_cast<std::uint64_t>(
                (std::numeric_limits<std::size_t>::max)()) ||
            root_.empty() || !root_.is_absolute())
            return false;

        try {
            const auto path = (root_ / std::filesystem::path(candidate.relative_path)).lexically_normal();
            if (!within(root_, path) || !safe_directory_chain(path.parent_path()))
                return false;

            std::error_code ec;
            const auto status = std::filesystem::symlink_status(path, ec);
            if (ec || !std::filesystem::is_regular_file(status) ||
                std::filesystem::is_symlink(status))
                return false;
#ifdef _WIN32
            const DWORD attributes = GetFileAttributesW(path.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES ||
                (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U)
                return false;
#endif
            const auto size = std::filesystem::file_size(path, ec);
            if (ec || size != candidate.size_bytes || size > maximum_file_bytes_)
                return false;

            std::ifstream input(path, std::ios::binary);
            if (!input) return false;
            output.resize(static_cast<std::size_t>(size));
            if (!output.empty())
                input.read(reinterpret_cast<char*>(output.data()),
                           static_cast<std::streamsize>(output.size()));
            if (!input || input.peek() != std::char_traits<char>::eof()) {
                output.clear();
                return false;
            }
            return true;
        } catch (...) {
            output.clear();
            return false;
        }
    }

private:
    static bool within(const std::filesystem::path& base,
                       const std::filesystem::path& path) {
        auto bi = base.begin();
        auto pi = path.begin();
        for (; bi != base.end(); ++bi, ++pi)
            if (pi == path.end() || *bi != *pi) return false;
        return true;
    }

    bool safe_directory_chain(const std::filesystem::path& parent) const {
        std::error_code ec;
        const auto relative = std::filesystem::relative(parent, root_, ec);
        if (ec) return false;
        auto current = root_;
        const auto root_status = std::filesystem::symlink_status(current, ec);
        if (ec || !std::filesystem::is_directory(root_status) ||
            std::filesystem::is_symlink(root_status)) return false;
        for (const auto& part : relative) {
            if (part == "." || part.empty()) continue;
            current /= part;
            const auto status = std::filesystem::symlink_status(current, ec);
            if (ec || !std::filesystem::is_directory(status) ||
                std::filesystem::is_symlink(status)) return false;
#ifdef _WIN32
            const DWORD attributes = GetFileAttributesW(current.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES ||
                (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U) return false;
#endif
        }
        return true;
    }

    std::filesystem::path root_;
    std::uint64_t maximum_file_bytes_;
};

} // namespace mtb::clone
