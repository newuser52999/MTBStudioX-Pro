#pragma once

#include "mtb_crc32.hpp"
#include "utf8_path.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <span>
#include <string>
#include <vector>

namespace mtb::stage {

// Write a ZIP32 archive containing stored (uncompressed) regular files.
// Entry names are encoded as UTF-8 and the UTF-8 filename flag is set.
// No external compression library is required.
inline bool write_stage_zip(const std::filesystem::path& directory,
                            std::ostream& out)
{
    namespace fs = std::filesystem;

    struct Entry {
        std::string name;
        std::uint32_t crc;
        std::uint32_t size;
        std::uint32_t offset;
    };

    std::vector<Entry> entries;
    std::uint64_t position = 0;

    const auto put = [&](std::uint32_t value, unsigned byte_count) {
        for (unsigned i = 0; i < byte_count; ++i) {
            out.put(static_cast<char>(value >> (8U * i)));
        }
        position += byte_count;
    };

    const auto write_bytes = [&](const char* data, std::size_t size) {
        out.write(data, static_cast<std::streamsize>(size));
        position += size;
    };

    try {
        if (!fs::is_directory(directory)) {
            return false;
        }

        for (const auto& file : fs::recursive_directory_iterator(directory)) {
            if (file.is_symlink()) {
                return false;
            }
            if (!file.is_regular_file()) {
                continue;
            }

            const std::string name = mtb::path_generic_utf8(
                file.path().lexically_relative(directory));

            const auto file_size = file.file_size();
            if (name.empty() || name.size() > 65535U ||
                file_size > 0xffffffffULL || entries.size() >= 65535U ||
                position + 30U + name.size() + file_size > 0xffffffffULL) {
                return false;
            }

            std::ifstream input(file.path(), std::ios::binary);
            if (!input) {
                return false;
            }

            // Shared table-driven CRC-32 (mtb_crc32.hpp); the read buffer lives
            // on the heap so packing on a worker thread needs no 64 KiB of stack.
            std::uint32_t crc = 0;
            std::vector<char> buffer(65536);
            std::uint64_t bytes_read = 0;
            while (input.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) || input.gcount() != 0) {
                const auto count = input.gcount();
                bytes_read += static_cast<std::uint64_t>(count);
                crc = mtb::hash::crc32_update(crc, std::span<const char>(buffer.data(), static_cast<std::size_t>(count)));
            }

            if (input.bad() || bytes_read != file_size) {
                return false;
            }
            input.clear();
            input.seekg(0);
            if (!input) {
                return false;
            }

            entries.push_back(Entry{
                name,
                crc,
                static_cast<std::uint32_t>(file_size),
                static_cast<std::uint32_t>(position)});

            put(0x04034b50U, 4);
            put(20U, 2);
            put(0x0800U, 2); // UTF-8 filenames
            put(0U, 2);
            put(0U, 2);
            put(33U, 2);
            put(crc, 4);
            put(static_cast<std::uint32_t>(file_size), 4);
            put(static_cast<std::uint32_t>(file_size), 4);
            put(static_cast<std::uint32_t>(name.size()), 2);
            put(0U, 2);
            write_bytes(name.data(), name.size());

            bytes_read = 0;
            while (input.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) || input.gcount() != 0) {
                const auto count = input.gcount();
                bytes_read += static_cast<std::uint64_t>(count);
                if (bytes_read > file_size) {
                    return false;
                }
                write_bytes(buffer.data(), static_cast<std::size_t>(count));
            }
            if (input.bad() || bytes_read != file_size || !out) {
                return false;
            }
        }

        const auto central_directory_offset = position;
        for (const auto& entry : entries) {
            if (position + 46U + entry.name.size() + 22U > 0xffffffffULL) {
                return false;
            }

            put(0x02014b50U, 4);
            put(20U, 2);
            put(20U, 2);
            put(0x0800U, 2);
            put(0U, 2);
            put(0U, 2);
            put(33U, 2);
            put(entry.crc, 4);
            put(entry.size, 4);
            put(entry.size, 4);
            put(static_cast<std::uint32_t>(entry.name.size()), 2);
            put(0U, 2);
            put(0U, 2);
            put(0U, 2);
            put(0U, 2);
            put(0U, 4);
            put(entry.offset, 4);
            write_bytes(entry.name.data(), entry.name.size());
        }

        const auto central_directory_size = position - central_directory_offset;
        put(0x06054b50U, 4);
        put(0U, 2);
        put(0U, 2);
        put(static_cast<std::uint32_t>(entries.size()), 2);
        put(static_cast<std::uint32_t>(entries.size()), 2);
        put(static_cast<std::uint32_t>(central_directory_size), 4);
        put(static_cast<std::uint32_t>(central_directory_offset), 4);
        put(0U, 2);
        return static_cast<bool>(out);
    } catch (...) {
        return false;
    }
}

} // namespace mtb::stage
