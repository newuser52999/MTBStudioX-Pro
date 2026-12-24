#pragma once
// MTBStudioX Pro — crash-conscious filesystem adapter for the creative AI archive.
// C++17. Uses same-directory staging and atomic rename/replace. Flush/close and
// read-back verification are provided; power-loss durability still depends on
// filesystem/device guarantees because standard C++ has no portable fsync API.
#include "mtb_ai_creative_knowledge_archive.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::ai::creative::archive_storage {

enum class LoadSource { None, Primary, Backup };

struct LoadResult {
    bool success = false;
    LoadSource source = LoadSource::None;
    bool primary_rejected = false;
    std::string error;
};

struct SaveResult {
    bool success = false;
    bool backup_updated = false;
    std::string error;
};

inline std::filesystem::path sibling(const std::filesystem::path& path,
                                     const char* suffix) {
    auto result = path;
    result += suffix;
    return result;
}

inline bool regular_file_exists(const std::filesystem::path& path, bool& exists) {
    std::error_code ec;
    exists = std::filesystem::exists(path, ec);
    if (ec) return false;
    if (!exists) return true;
    return std::filesystem::is_regular_file(path, ec) && !ec;
}

inline bool read_bounded(const std::filesystem::path& path, std::string& bytes,
                         std::string* error = nullptr) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    bool exists = false;
    if (!regular_file_exists(path, exists) || !exists)
        return fail("Archive file is missing or is not a regular file.");
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size == 0 || size > 32u * 1024u * 1024u)
        return fail("Archive file size is invalid.");
    std::ifstream in(path, std::ios::binary);
    if (!in || !in.is_open()) return fail("Unable to open archive file.");
    std::string candidate(static_cast<std::size_t>(size), '\0');
    in.read(&candidate[0], static_cast<std::streamsize>(candidate.size()));
    if (!in || in.peek() != std::char_traits<char>::eof())
        return fail("Archive read was incomplete or changed during read.");
    bytes.swap(candidate);
    if (error) error->clear();
    return true;
}

inline bool write_verified(const std::filesystem::path& path,
                           const std::string& bytes,
                           std::string* error = nullptr) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (bytes.empty() || bytes.size() > 32u * 1024u * 1024u)
        return fail("Archive payload is empty or exceeds the 32 MiB limit.");
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out || !out.is_open()) return fail("Unable to create archive staging file.");
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.flush();
        const bool flushed = static_cast<bool>(out);
        out.close();
        if (!flushed || out.fail()) return fail("Archive staging write or close failed.");
    }
    std::string verified;
    if (!read_bounded(path, verified, error)) return false;
    if (verified != bytes) return fail("Archive staging read-back did not match payload.");
    if (error) error->clear();
    return true;
}

inline bool atomic_replace(const std::filesystem::path& staged,
                          const std::filesystem::path& destination) {
#ifdef _WIN32
    return MoveFileExW(staged.c_str(), destination.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    std::filesystem::rename(staged, destination, ec);
    return !ec;
#endif
}

inline bool save(const std::filesystem::path& primary,
                 const CreativeKnowledgeArchive& archive,
                 SaveResult* result = nullptr) {
    SaveResult local;
    auto fail = [&](const char* message) {
        local.error = message;
        if (result) *result = local;
        return false;
    };
    if (primary.empty()) return fail("Primary archive path is empty.");
    std::error_code ec;
    const auto parent = primary.parent_path();
    if (!parent.empty() && !std::filesystem::is_directory(parent, ec))
        return fail("Archive parent directory does not exist.");
    if (ec) return fail("Unable to inspect archive parent directory.");

    const auto staged = sibling(primary, ".tmp");
    const auto backup = sibling(primary, ".bak");
    const auto staged_backup = sibling(primary, ".bak.tmp");
    const auto bytes = archive.serialize();
    if (!write_verified(staged, bytes, &local.error)) {
        if (result) *result = local;
        return false;
    }

    bool primary_exists = false;
    if (!regular_file_exists(primary, primary_exists)) {
        std::filesystem::remove(staged, ec);
        return fail("Existing primary archive is not a regular file.");
    }
    if (primary_exists) {
        std::string old_bytes;
        if (!read_bounded(primary, old_bytes, &local.error)) {
            std::filesystem::remove(staged, ec);
            if (result) *result = local;
            return false;
        }
        // Never overwrite a known-good backup with a corrupt/truncated primary.
        // Validate the old primary with a temporary archive using the same
        // repository identity before promoting it to the recovery slot.
        CreativeKnowledgeArchive prior_archive(archive.repository_id());
        if (prior_archive.load(old_bytes)) {
            if (!write_verified(staged_backup, old_bytes, &local.error)) {
                std::filesystem::remove(staged, ec);
                std::filesystem::remove(staged_backup, ec);
                if (result) *result = local;
                return false;
            }
            if (!atomic_replace(staged_backup, backup)) {
                std::filesystem::remove(staged, ec);
                std::filesystem::remove(staged_backup, ec);
                return fail("Unable to atomically publish previous verified archive as backup.");
            }
            local.backup_updated = true;
        }
    }

    if (!atomic_replace(staged, primary)) {
        std::filesystem::remove(staged, ec);
        return fail("Unable to atomically replace primary archive.");
    }
    local.success = true;
    if (result) *result = local;
    return true;
}

inline LoadResult load(const std::filesystem::path& primary,
                       CreativeKnowledgeArchive& archive) {
    LoadResult result;
    if (primary.empty()) {
        result.error = "Primary archive path is empty.";
        return result;
    }
    std::string bytes;
    std::string primary_error;
    if (read_bounded(primary, bytes, &primary_error)) {
        if (archive.load(bytes, &primary_error)) {
            result.success = true;
            result.source = LoadSource::Primary;
            return result;
        }
    }
    result.primary_rejected = true;
    result.error = primary_error;
    const auto backup = sibling(primary, ".bak");
    std::string backup_bytes;
    std::string backup_error;
    if (read_bounded(backup, backup_bytes, &backup_error) &&
        archive.load(backup_bytes, &backup_error)) {
        result.success = true;
        result.source = LoadSource::Backup;
        result.error = "Primary archive rejected; recovered the previous verified backup.";
        return result;
    }
    result.error = "Primary archive rejected (" + primary_error +
        "); backup recovery failed (" + backup_error + ").";
    return result;
}

} // namespace mtb::ai::creative::archive_storage
