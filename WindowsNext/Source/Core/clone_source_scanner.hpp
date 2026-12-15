#pragma once
#include "clone_source_importer.hpp"

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::clone {

struct SourceScanResult {
    ImportError error = ImportError::None;
    std::vector<ImportCandidate> candidates;
    [[nodiscard]] explicit operator bool() const noexcept {
        return error == ImportError::None && !candidates.empty();
    }
};

// Scans only beneath an explicitly selected root. Selection of the root is the
// caller's authorization boundary; reparse points and symlinks are never followed.
class CloneSourceScanner final {
public:
    [[nodiscard]] SourceScanResult scan(
        const std::filesystem::path& root,
        const ImportPolicy& policy = {}) const noexcept
    {
        SourceScanResult result;
        try {
            if (root.empty() || !root.is_absolute()) {
                result.error = ImportError::AbsolutePath;
                return result;
            }
            std::error_code ec;
            const auto root_status = std::filesystem::symlink_status(root, ec);
            if (ec || !std::filesystem::is_directory(root_status) ||
                std::filesystem::is_symlink(root_status)
#ifdef _WIN32
                || has_reparse(root)
#endif
            ) {
                result.error = ImportError::SymbolicLinkRejected;
                return result;
            }

            std::filesystem::recursive_directory_iterator it(
                root, std::filesystem::directory_options::none, ec), end;
            if (ec) {
                result.error = ImportError::SymbolicLinkRejected;
                return result;
            }
            for (; it != end; it.increment(ec)) {
                if (ec) {
                    result.error = ImportError::SymbolicLinkRejected;
                    result.candidates.clear();
                    return result;
                }
                const auto path = it->path();
                const auto status = it->symlink_status(ec);
                if (ec) {
                    result.error = ImportError::SymbolicLinkRejected;
                    result.candidates.clear();
                    return result;
                }
                if (std::filesystem::is_symlink(status)
#ifdef _WIN32
                    || has_reparse(path)
#endif
                ) {
                    if (it->is_directory(ec)) it.disable_recursion_pending();
                    result.error = ImportError::SymbolicLinkRejected;
                    result.candidates.clear();
                    return result;
                }
                if (!std::filesystem::is_regular_file(status)) continue;

                const auto relative = std::filesystem::relative(path, root, ec);
                if (ec) {
                    result.error = ImportError::InvalidPathCharacter;
                    result.candidates.clear();
                    return result;
                }
                const auto relative_text = relative.generic_string();
                const auto size = std::filesystem::file_size(path, ec);
                if (ec) {
                    result.error = ImportError::FileTooLarge;
                    result.candidates.clear();
                    return result;
                }
                result.candidates.push_back(
                    {relative_text, size, true, false});
                if (result.candidates.size() > policy.max_files) {
                    result.error = ImportError::TooManyFiles;
                    result.candidates.clear();
                    return result;
                }
            }
            const auto plan = CloneSourceImporter::plan(result.candidates, policy);
            if (!plan) {
                result.error = plan.error;
                result.candidates.clear();
            }
            return result;
        } catch (...) {
            result.error = ImportError::InvalidPathCharacter;
            result.candidates.clear();
            return result;
        }
    }

private:
#ifdef _WIN32
    static bool has_reparse(const std::filesystem::path& path) noexcept {
        const DWORD attributes = GetFileAttributesW(path.c_str());
        return attributes == INVALID_FILE_ATTRIBUTES ||
               (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U;
    }
#endif
};

} // namespace mtb::clone
