#pragma once
#include "clone_folder_manager.hpp"
#include "clone_source_importer.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif
#endif

// Stages imported clone source files into the project's working-data folder.
//
// Safety model (19 Dec 2026 repair):
//  * Every parent directory is created and opened one level at a time and kept
//    open while the file is written, refusing symbolic links, junctions and other
//    reparse points. On POSIX the walk is handle-relative (openat/mkdirat), so a
//    directory swapped for a link mid-write cannot redirect the file. On Windows
//    each directory handle is held without FILE_SHARE_DELETE, so it cannot be
//    renamed, deleted or replaced while the file is staged.
//  * The partial file has an unpredictable name and is created exclusively
//    (O_CREAT|O_EXCL|O_NOFOLLOW / CREATE_NEW); an existing file or link at that
//    name is never opened, truncated or adopted.
//  * Publication never replaces: link() + unlink() or renameat2(RENAME_NOREPLACE)
//    on POSIX, MoveFileExW without MOVEFILE_REPLACE_EXISTING on Windows. Of two
//    concurrent writers to one destination exactly one succeeds.
//  * The partial file is removed on every failure path (RAII), including a
//    producer that throws.
//  * write() and write_stream() share one implementation.
namespace mtb::clone {

enum class StageFileError {
    None, InvalidPath, FolderSetupFailed, LinkOrReparsePoint,
    DestinationExists, SizeMismatch, WriteFailed, PublishFailed
};

namespace detail {

#ifdef _WIN32
class OwnedHandle final {
public:
    OwnedHandle() = default;
    explicit OwnedHandle(HANDLE h) noexcept : h_(h) {}
    OwnedHandle(const OwnedHandle&) = delete;
    OwnedHandle& operator=(const OwnedHandle&) = delete;
    OwnedHandle(OwnedHandle&& o) noexcept : h_(o.h_) { o.h_ = INVALID_HANDLE_VALUE; }
    OwnedHandle& operator=(OwnedHandle&& o) noexcept {
        if (this != &o) { reset(); h_ = o.h_; o.h_ = INVALID_HANDLE_VALUE; }
        return *this;
    }
    ~OwnedHandle() { reset(); }
    [[nodiscard]] bool valid() const noexcept { return h_ != INVALID_HANDLE_VALUE && h_ != nullptr; }
    [[nodiscard]] HANDLE get() const noexcept { return h_; }
    void reset() noexcept { if (valid()) CloseHandle(h_); h_ = INVALID_HANDLE_VALUE; }
private:
    HANDLE h_ = INVALID_HANDLE_VALUE;
};
#else
class OwnedFd final {
public:
    OwnedFd() = default;
    explicit OwnedFd(int fd) noexcept : fd_(fd) {}
    OwnedFd(const OwnedFd&) = delete;
    OwnedFd& operator=(const OwnedFd&) = delete;
    OwnedFd(OwnedFd&& o) noexcept : fd_(o.fd_) { o.fd_ = -1; }
    OwnedFd& operator=(OwnedFd&& o) noexcept {
        if (this != &o) { reset(); fd_ = o.fd_; o.fd_ = -1; }
        return *this;
    }
    ~OwnedFd() { reset(); }
    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }
    [[nodiscard]] int get() const noexcept { return fd_; }
    void reset() noexcept { if (fd_ >= 0) ::close(fd_); fd_ = -1; }
private:
    int fd_ = -1;
};
#endif

inline std::string unique_partial_suffix() {
    static std::atomic<std::uint64_t> counter{0U};
    thread_local std::mt19937_64 engine{[] {
        std::random_device device;
        return (static_cast<std::uint64_t>(device()) << 32U) ^ device();
    }()};
#ifdef _WIN32
    const auto process = static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    const auto process = static_cast<std::uint64_t>(::getpid());
#endif
    return ".mtb-partial-" + std::to_string(process) + "-" +
           std::to_string(counter.fetch_add(1U, std::memory_order_relaxed)) + "-" +
           std::to_string(engine());
}

} // namespace detail

class CloneWorkingFileStore final {
public:
    using Sink = std::function<bool(std::span<const std::byte>)>;
    using Producer = std::function<bool(const Sink&)>;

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
            return stage(relative_path, expected_size,
                [contents](const Sink& sink) { return sink(contents); });
        } catch (...) {
            return StageFileError::WriteFailed;
        }
    }

    // Stream into a private partial file and publish only after the producer
    // completes and the exact declared byte count has been written.
    [[nodiscard]] StageFileError write_stream(
        std::string_view relative_path,
        std::uint64_t expected_size,
        const Producer& producer) const noexcept
    {
        if (CloneSourceImporter::validate_relative_path(relative_path) != ImportError::None)
            return StageFileError::InvalidPath;
        if (!producer) return StageFileError::WriteFailed;
        try {
            return stage(relative_path, expected_size, producer);
        } catch (...) {
            return StageFileError::WriteFailed;
        }
    }

private:
    static bool split_components(std::string_view relative_path,
                                 std::vector<std::filesystem::path>& parts) {
        const auto normal = std::filesystem::path(relative_path).lexically_normal();
        if (normal.empty() || normal.is_absolute() || normal.has_root_name() ||
            normal.has_root_directory())
            return false;
        for (const auto& part : normal) {
            if (part.empty() || part == "." || part == "..") return false;
            parts.push_back(part);
        }
        return !parts.empty();
    }

    StageFileError stage(std::string_view relative_path, std::uint64_t expected_size,
                         const Producer& producer) const {
        std::vector<std::filesystem::path> parts;
        if (!split_components(relative_path, parts))
            return StageFileError::InvalidPath;
        if (CloneFolderManager(layout_).ensure_created() != FolderCreateError::None)
            return StageFileError::FolderSetupFailed;
        const auto leaf = parts.back();
        parts.pop_back();
        return stage_native(parts, leaf, expected_size, producer);
    }

#ifndef _WIN32
    static int open_directory_at(int parent, const char* name) noexcept {
        int fd;
        do {
            fd = ::openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        } while (fd < 0 && errno == EINTR);
        return fd;
    }

    static bool write_all(int fd, std::span<const std::byte> chunk) noexcept {
        const auto* data = reinterpret_cast<const char*>(chunk.data());
        std::size_t remaining = chunk.size();
        while (remaining > 0U) {
            const auto n = ::write(fd, data, remaining);
            if (n < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            data += n;
            remaining -= static_cast<std::size_t>(n);
        }
        return true;
    }

    // Returns 0 on success, otherwise the errno of the failed publication.
    static int publish_no_replace(int dir, const std::string& from, const std::string& to) noexcept {
        if (::linkat(dir, from.c_str(), dir, to.c_str(), 0) == 0) {
            ::unlinkat(dir, from.c_str(), 0);
            return 0;
        }
        const int link_error = errno;
        if (link_error == EEXIST) return EEXIST;
#if defined(__linux__) && defined(SYS_renameat2)
        // File systems without hard links (FAT, some FUSE/network mounts).
        constexpr unsigned rename_noreplace = 1U; // RENAME_NOREPLACE
        if (::syscall(SYS_renameat2, dir, from.c_str(), dir, to.c_str(), rename_noreplace) == 0)
            return 0;
        return errno;
#else
        return link_error; // fail closed: never fall back to a replacing rename
#endif
    }

    StageFileError stage_native(const std::vector<std::filesystem::path>& parents,
                                const std::filesystem::path& leaf,
                                std::uint64_t expected_size,
                                const Producer& producer) const {
        detail::OwnedFd dir{::open(layout_.working_data().c_str(),
                                   O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)};
        if (!dir.valid())
            return (errno == ELOOP || errno == ENOTDIR) ? StageFileError::LinkOrReparsePoint
                                                        : StageFileError::FolderSetupFailed;
        for (const auto& part : parents) {
            const std::string name = part.string();
            if (::mkdirat(dir.get(), name.c_str(), 0755) != 0 && errno != EEXIST)
                return StageFileError::WriteFailed;
            detail::OwnedFd next{open_directory_at(dir.get(), name.c_str())};
            if (!next.valid())
                return (errno == ELOOP || errno == ENOTDIR) ? StageFileError::LinkOrReparsePoint
                                                            : StageFileError::WriteFailed;
            dir = std::move(next);
        }

        const std::string leaf_name = leaf.string();
        struct stat existing{};
        if (::fstatat(dir.get(), leaf_name.c_str(), &existing, AT_SYMLINK_NOFOLLOW) == 0)
            return StageFileError::DestinationExists;
        if (errno != ENOENT) return StageFileError::WriteFailed;

        std::string partial_name;
        detail::OwnedFd file;
        for (int attempt = 0; attempt < 16 && !file.valid(); ++attempt) {
            partial_name = "." + leaf_name + detail::unique_partial_suffix();
            int fd;
            do {
                fd = ::openat(dir.get(), partial_name.c_str(),
                              O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
            } while (fd < 0 && errno == EINTR);
            if (fd >= 0) file = detail::OwnedFd{fd};
            else if (errno != EEXIST) return StageFileError::WriteFailed;
        }
        if (!file.valid()) return StageFileError::WriteFailed;

        struct PartialGuard {
            detail::OwnedFd& file; int dir; const std::string& name; bool armed = true;
            ~PartialGuard() { if (armed) { file.reset(); ::unlinkat(dir, name.c_str(), 0); } }
        } guard{file, dir.get(), partial_name};

        std::uint64_t written = 0U;
        bool sink_failed = false;
        const Sink sink = [&](std::span<const std::byte> chunk) {
            if (sink_failed || chunk.size() > expected_size - written) {
                sink_failed = true;
                return false;
            }
            if (!write_all(file.get(), chunk)) {
                sink_failed = true;
                return false;
            }
            written += static_cast<std::uint64_t>(chunk.size());
            return true;
        };
        bool produced = false;
        try { produced = producer(sink); } catch (...) { produced = false; }
        if (!produced || sink_failed || written != expected_size)
            return written != expected_size ? StageFileError::SizeMismatch
                                            : StageFileError::WriteFailed;
        if (::fsync(file.get()) != 0) return StageFileError::WriteFailed;
        file.reset();

        const int result = publish_no_replace(dir.get(), partial_name, leaf_name);
        if (result == EEXIST) return StageFileError::DestinationExists;
        if (result != 0) return StageFileError::PublishFailed;
        guard.armed = false;
        ::fsync(dir.get());
        return StageFileError::None;
    }
#else
    static bool is_plain_directory(HANDLE h) noexcept {
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(h, &info)) return false;
        return (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0U &&
               (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0U;
    }

    // FILE_LIST_DIRECTORY takes part in share-mode checks, so holding it without
    // FILE_SHARE_DELETE blocks rename/delete of the directory until released.
    static detail::OwnedHandle hold_directory(const std::filesystem::path& path) noexcept {
        return detail::OwnedHandle{CreateFileW(
            path.c_str(), FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    }

    StageFileError stage_native(const std::vector<std::filesystem::path>& parents,
                                const std::filesystem::path& leaf,
                                std::uint64_t expected_size,
                                const Producer& producer) const {
        std::vector<detail::OwnedHandle> held;
        auto current = layout_.working_data();
        {
            auto h = hold_directory(current);
            if (!h.valid()) return StageFileError::FolderSetupFailed;
            if (!is_plain_directory(h.get())) return StageFileError::LinkOrReparsePoint;
            held.push_back(std::move(h));
        }
        for (const auto& part : parents) {
            current /= part;
            if (!CreateDirectoryW(current.c_str(), nullptr) &&
                GetLastError() != ERROR_ALREADY_EXISTS)
                return StageFileError::WriteFailed;
            auto h = hold_directory(current);
            if (!h.valid()) return StageFileError::WriteFailed;
            if (!is_plain_directory(h.get())) return StageFileError::LinkOrReparsePoint;
            held.push_back(std::move(h));
        }

        const auto destination = current / leaf;
        if (GetFileAttributesW(destination.c_str()) != INVALID_FILE_ATTRIBUTES)
            return StageFileError::DestinationExists;
        const DWORD probe = GetLastError();
        if (probe != ERROR_FILE_NOT_FOUND && probe != ERROR_PATH_NOT_FOUND)
            return StageFileError::WriteFailed;

        std::filesystem::path partial;
        detail::OwnedHandle file;
        for (int attempt = 0; attempt < 16 && !file.valid(); ++attempt) {
            partial = current / (L"." + leaf.wstring() +
                std::filesystem::path(detail::unique_partial_suffix()).wstring());
            file = detail::OwnedHandle{CreateFileW(
                partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
            if (!file.valid()) {
                const DWORD e = GetLastError();
                if (e != ERROR_FILE_EXISTS && e != ERROR_ALREADY_EXISTS)
                    return StageFileError::WriteFailed;
            }
        }
        if (!file.valid()) return StageFileError::WriteFailed;

        // Close the handle before deleting: it was opened without
        // FILE_SHARE_DELETE, so DeleteFileW on an open partial fails.
        struct PartialGuard {
            detail::OwnedHandle& handle; const std::filesystem::path& path; bool armed = true;
            ~PartialGuard() { if (armed) { handle.reset(); DeleteFileW(path.c_str()); } }
        } guard{file, partial};

        std::uint64_t written = 0U;
        bool sink_failed = false;
        const Sink sink = [&](std::span<const std::byte> chunk) {
            if (sink_failed || chunk.size() > expected_size - written) {
                sink_failed = true;
                return false;
            }
            const auto* data = reinterpret_cast<const char*>(chunk.data());
            std::size_t remaining = chunk.size();
            while (remaining > 0U) {
                const DWORD step = remaining > 0x40000000U ? 0x40000000U
                                                           : static_cast<DWORD>(remaining);
                DWORD done = 0U;
                if (!WriteFile(file.get(), data, step, &done, nullptr) || done == 0U) {
                    sink_failed = true;
                    return false;
                }
                data += done;
                remaining -= done;
            }
            written += static_cast<std::uint64_t>(chunk.size());
            return true;
        };
        bool produced = false;
        try { produced = producer(sink); } catch (...) { produced = false; }
        if (!produced || sink_failed || written != expected_size)
            return written != expected_size ? StageFileError::SizeMismatch
                                            : StageFileError::WriteFailed;
        if (!FlushFileBuffers(file.get())) return StageFileError::WriteFailed;
        file.reset();

        if (!MoveFileExW(partial.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH)) {
            const DWORD e = GetLastError();
            return (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS)
                ? StageFileError::DestinationExists : StageFileError::PublishFailed;
        }
        guard.armed = false;
        return StageFileError::None;
    }
#endif

    CloneFolderLayout layout_;
};

} // namespace mtb::clone
