// Copyright © 2026 MTBSTUDIOX.
#pragma once

// C++17 compatibility: this header is included by sim_make_asset_catalog.hpp.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_set>
#include <set>
#include <utility>
#include <vector>

namespace mtb::clone {

enum class ImportedFileKind : std::uint8_t {
    SourceCode,
    ThreeDModel,
    StageOrImage,
    Animation,
    Video,
    Audio,
    Archive,
    Document,
    Unknown
};

enum class ImportError : std::uint8_t {
    None,
    EmptyBatch,
    TooManyFiles,
    FileTooLarge,
    BatchTooLarge,
    EmptyPath,
    AbsolutePath,
    TraversalPath,
    InvalidPathCharacter,
    DuplicatePath,
    SymbolicLinkRejected,
    UnauthorisedSource
};

struct ImportCandidate {
    std::string relative_path;
    std::uint64_t size_bytes = 0U;
    bool user_authorised = false;
    bool symbolic_link = false;
};

struct ImportPolicy {
    std::size_t max_files = 100000U;
    std::uint64_t max_file_bytes = 2ULL * 1024ULL * 1024ULL * 1024ULL;
    std::uint64_t max_total_bytes = 50ULL * 1024ULL * 1024ULL * 1024ULL;
    bool reject_symbolic_links = true;
    bool require_authorisation = true;
};

struct ImportedFile {
    std::string relative_path;
    ImportedFileKind kind = ImportedFileKind::Unknown;
    std::uint64_t size_bytes = 0U;
};

struct ImportPlan {
    ImportError error = ImportError::None;
    std::vector<ImportedFile> files;
    std::uint64_t total_bytes = 0U;

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return error == ImportError::None && !files.empty();
    }
};

class CloneSourceImporter final {
public:
    [[nodiscard]] static ImportPlan plan(
        const std::vector<ImportCandidate>& candidates,
        const ImportPolicy& policy = {})
    {
        ImportPlan result;
        if (candidates.empty()) {
            result.error = ImportError::EmptyBatch;
            return result;
        }
        if (candidates.size() > policy.max_files) {
            result.error = ImportError::TooManyFiles;
            return result;
        }

        result.files.reserve(candidates.size());
        std::unordered_set<std::string> seen;
        seen.reserve(candidates.size());
        std::set<std::string> ordered_paths;

        for (const auto& candidate : candidates) {
            if (policy.require_authorisation && !candidate.user_authorised) {
                result.error = ImportError::UnauthorisedSource;
                result.files.clear();
                result.total_bytes = 0U;
                return result;
            }
            if (policy.reject_symbolic_links && candidate.symbolic_link) {
                result.error = ImportError::SymbolicLinkRejected;
                result.files.clear();
                result.total_bytes = 0U;
                return result;
            }
            const auto path_error = validate_relative_path(candidate.relative_path);
            if (path_error != ImportError::None) {
                result.error = path_error;
                result.files.clear();
                result.total_bytes = 0U;
                return result;
            }
            if (candidate.size_bytes > policy.max_file_bytes) {
                result.error = ImportError::FileTooLarge;
                result.files.clear();
                result.total_bytes = 0U;
                return result;
            }
            if (candidate.size_bytes >
                policy.max_total_bytes - result.total_bytes) {
                result.error = ImportError::BatchTooLarge;
                result.files.clear();
                result.total_bytes = 0U;
                return result;
            }

            const auto key = comparison_key(candidate.relative_path);
            const std::string directory_prefix = key + "/";
            const auto next = ordered_paths.lower_bound(directory_prefix);
            bool conflict = next != ordered_paths.end() &&
                            has_prefix(*next, directory_prefix);
            for (auto pos = key.find('/'); pos != std::string::npos;
                 pos = key.find('/', pos + 1U)) {
                if (seen.find(key.substr(0, pos)) != seen.end()) {
                    conflict = true;
                    break;
                }
            }
            if (conflict || !seen.insert(key).second) {
                result.error = ImportError::DuplicatePath;
                result.files.clear();
                result.total_bytes = 0U;
                return result;
            }

            ordered_paths.insert(key);
            result.total_bytes += candidate.size_bytes;
            result.files.push_back(
                {candidate.relative_path, classify(candidate.relative_path),
                 candidate.size_bytes});
        }

        return result;
    }

    [[nodiscard]] static ImportError validate_relative_path(
        std::string_view path)
    {
        if (path.empty()) {
            return ImportError::EmptyPath;
        }
        if (path.front() == '/' || path.front() == '\\' ||
            (path.size() >= 2U &&
             std::isalpha(static_cast<unsigned char>(path[0])) != 0 &&
             path[1] == ':')) {
            return ImportError::AbsolutePath;
        }

        std::string segment;
        segment.reserve(path.size());
        for (const char ch : path) {
            const auto byte = static_cast<unsigned char>(ch);
            if (byte < 0x20U || ch == ':' || ch == '*' || ch == '?' ||
                ch == '"' || ch == '<' || ch == '>' || ch == '|') {
                return ImportError::InvalidPathCharacter;
            }
            if (ch == '/' || ch == '\\') {
                if (segment == "..") {
                    return ImportError::TraversalPath;
                }
                if (invalid_segment(segment)) {
                    return ImportError::InvalidPathCharacter;
                }
                segment.clear();
            } else {
                segment.push_back(ch);
            }
        }
        if (segment == "..") {
            return ImportError::TraversalPath;
        }
        if (invalid_segment(segment)) {
            return ImportError::InvalidPathCharacter;
        }
        return ImportError::None;
    }

    [[nodiscard]] static ImportedFileKind classify(
        std::string_view path)
    {
        const auto separator = path.find_last_of("/\\");
        const auto dot = path.find_last_of('.');
        if (dot == std::string_view::npos ||
            (separator != std::string_view::npos && dot < separator)) {
            return ImportedFileKind::Unknown;
        }

        std::string extension;
        extension.reserve(path.size() - dot);
        for (std::size_t i = dot; i < path.size(); ++i) {
            extension.push_back(static_cast<char>(
                std::tolower(static_cast<unsigned char>(path[i]))));
        }

        if (is_one_of(extension, {".c", ".cc", ".cpp", ".cxx", ".h",
                                  ".hh", ".hpp", ".hxx", ".cs", ".rs",
                                  ".glsl", ".hlsl"})) {
            return ImportedFileKind::SourceCode;
        }
        if (is_one_of(extension, {".obj", ".fbx", ".gltf", ".glb", ".stl",
                                  ".ply", ".blend", ".usd", ".usdz"})) {
            return ImportedFileKind::ThreeDModel;
        }
        if (is_one_of(extension, {".png", ".jpg", ".jpeg", ".tga", ".bmp",
                                  ".webp", ".exr", ".hdr", ".terrain",
                                  ".stage"})) {
            return ImportedFileKind::StageOrImage;
        }
        if (is_one_of(extension, {".anim", ".fbxanim", ".bvh", ".gltfanim"})) {
            return ImportedFileKind::Animation;
        }
        if (is_one_of(extension, {".mp4", ".mov", ".mkv", ".webm", ".avi"})) {
            return ImportedFileKind::Video;
        }
        if (is_one_of(extension, {".wav", ".flac", ".ogg", ".mp3", ".aiff",
                                  ".opus"})) {
            return ImportedFileKind::Audio;
        }
        if (is_one_of(extension, {".zip", ".7z", ".tar", ".gz", ".rar"})) {
            return ImportedFileKind::Archive;
        }
        if (is_one_of(extension, {".txt", ".md", ".json", ".xml", ".yaml",
                                  ".yml", ".toml", ".ini"})) {
            return ImportedFileKind::Document;
        }
        return ImportedFileKind::Unknown;
    }

private:
    [[nodiscard]] static bool invalid_segment(std::string_view segment)
    {
        if (segment.empty() || segment.size() > 255U ||
            segment.back() == '.' || segment.back() == ' ') {
            return true;
        }
        auto stem = segment.substr(0, segment.find('.'));
        while (!stem.empty() && stem.back() == ' ') {
            stem.remove_suffix(1U);
        }
        std::string name;
        for (const char ch : stem) {
            name.push_back(static_cast<char>(
                std::toupper(static_cast<unsigned char>(ch))));
        }
        return name == "CON" || name == "PRN" || name == "AUX" ||
               name == "NUL" || name == "CONIN$" || name == "CONOUT$" ||
               (name.size() == 4U &&
                (has_prefix(name, "COM") || has_prefix(name, "LPT")) &&
                name[3] >= '0' && name[3] <= '9');
    }

    [[nodiscard]] static bool has_prefix(std::string_view value,
                                         std::string_view prefix) noexcept
    {
        return value.size() >= prefix.size() &&
               value.compare(0U, prefix.size(), prefix) == 0;
    }

    [[nodiscard]] static bool is_one_of(
        const std::string& value,
        std::initializer_list<std::string_view> choices) noexcept
    {
        return std::find(choices.begin(), choices.end(), value) !=
               choices.end();
    }

    [[nodiscard]] static std::string comparison_key(std::string_view path)
    {
        std::string key;
        key.reserve(path.size());
        for (const char ch : path) {
            const char normalized = ch == '\\' ? '/' : ch;
            key.push_back(static_cast<char>(
                std::tolower(static_cast<unsigned char>(normalized))));
        }
        return key;
    }
};

} // namespace mtb::clone
