#pragma once

#include "voice_asset_registry.hpp"
#include "voice_audio_buffer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <istream>
#include <memory>
#include <new>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace mtb::audio {

enum class VoiceStorageError : std::uint8_t {
    None,
    InvalidPath,
    InvalidId,
    InvalidAudio,
    InvalidHeader,
    UnsupportedFormat,
    CapacityExceeded,
    ReadFailed,
    WriteFailed,
    AllocationFailed,
    AlreadyExists,
    RegistryRejected
};

[[nodiscard]] constexpr std::string_view
voice_storage_error_name(
    VoiceStorageError error) noexcept
{
    using enum VoiceStorageError;

    switch (error) {
        case None: return "None";
        case InvalidPath: return "InvalidPath";
        case InvalidId: return "InvalidId";
        case InvalidAudio: return "InvalidAudio";
        case InvalidHeader: return "InvalidHeader";
        case UnsupportedFormat:
            return "UnsupportedFormat";
        case CapacityExceeded:
            return "CapacityExceeded";
        case ReadFailed: return "ReadFailed";
        case WriteFailed: return "WriteFailed";
        case AllocationFailed:
            return "AllocationFailed";
        case AlreadyExists: return "AlreadyExists";
        case RegistryRejected:
            return "RegistryRejected";
    }

    return "Unknown";
}

struct VoiceStorageResult {
    VoiceStorageError error =
        VoiceStorageError::None;

    std::shared_ptr<const VoiceAudioBuffer> audio;

    [[nodiscard]] explicit operator bool()
        const noexcept
    {
        return error == VoiceStorageError::None &&
               audio != nullptr;
    }
};

class VoiceWavStorage final {
public:
    static constexpr std::uint32_t max_data_bytes =
        128U * 1024U * 1024U;

    static constexpr std::uint32_t max_file_bytes =
        max_data_bytes + 1024U * 1024U;

    [[nodiscard]] static VoiceStorageError
    validate_writable(
        const VoiceAudioBuffer& audio) noexcept
    {
        using enum VoiceStorageError;

        if (!audio.valid()) {
            return InvalidAudio;
        }

        if (audio.channels == 0U ||
            audio.channels > 2U ||
            audio.sample_rate < 8'000U ||
            audio.sample_rate > 192'000U) {
            return UnsupportedFormat;
        }

        if (audio.samples.size() >
            max_data_bytes / 2U) {
            return CapacityExceeded;
        }

        return None;
    }

    [[nodiscard]] static VoiceStorageResult read(
        std::istream& input)
    {
        using enum VoiceStorageError;

        try {
            std::uint32_t riff_size = 0U;

            if (!read_tag(input, "RIFF") ||
                !read_u32(input, riff_size) ||
                !read_tag(input, "WAVE")) {
                return {InvalidHeader, nullptr};
            }

            if (riff_size < 4U ||
                riff_size > max_file_bytes) {
                return {CapacityExceeded, nullptr};
            }

            std::uint32_t remaining = riff_size - 4U;

            std::uint16_t format = 0U;
            std::uint16_t channels = 0U;
            std::uint16_t bits = 0U;
            std::uint16_t alignment = 0U;

            std::uint32_t rate = 0U;
            std::uint32_t byte_rate = 0U;

            bool format_found = false;
            std::shared_ptr<VoiceAudioBuffer> audio;

            while (remaining >= 8U) {
                std::array<char, 4> tag{};
                std::uint32_t size = 0U;

                if (!input.read(tag.data(), 4) ||
                    !read_u32(input, size)) {
                    return {ReadFailed, nullptr};
                }

                remaining -= 8U;

                const auto padded =
                    static_cast<std::uint64_t>(size) +
                    (size & 1U);

                if (padded > remaining) {
                    return {InvalidHeader, nullptr};
                }

                const std::string_view name(
                    tag.data(), tag.size());

                if (name == "fmt ") {
                    if (format_found || size < 16U) {
                        return {InvalidHeader, nullptr};
                    }

                    if (!read_u16(input, format) ||
                        !read_u16(input, channels) ||
                        !read_u32(input, rate) ||
                        !read_u32(input, byte_rate) ||
                        !read_u16(input, alignment) ||
                        !read_u16(input, bits)) {
                        return {ReadFailed, nullptr};
                    }

                    if (format != 1U ||
                        bits != 16U ||
                        channels == 0U ||
                        channels > 2U ||
                        rate < 8'000U ||
                        rate > 192'000U) {
                        return {
                            UnsupportedFormat, nullptr};
                    }

                    if (alignment != channels * 2U ||
                        byte_rate != rate * alignment) {
                        return {InvalidHeader, nullptr};
                    }

                    if (!skip(input, size - 16U)) {
                        return {ReadFailed, nullptr};
                    }

                    format_found = true;
                }
                else if (name == "data") {
                    if (!format_found || audio ||
                        size == 0U ||
                        size % alignment != 0U) {
                        return {InvalidHeader, nullptr};
                    }

                    const std::size_t sample_count =
                        static_cast<std::size_t>(
                            size / 2U);

                    if (size > max_data_bytes ||
                        sample_count >
                            VoiceAudioBuffer::max_samples) {
                        return {
                            CapacityExceeded, nullptr};
                    }

                    audio =
                        std::make_shared<VoiceAudioBuffer>();

                    audio->sample_rate = rate;
                    audio->channels = channels;
                    audio->samples.resize(sample_count);

                    std::size_t sample_index = 0U;
                    std::size_t bytes_left = size;
                    std::array<unsigned char, 4096>
                        chunk{};

                    while (bytes_left != 0U) {
                        const auto amount = (std::min)(
                            bytes_left, chunk.size());

                        if (!input.read(
                                reinterpret_cast<char*>(
                                    chunk.data()),
                                static_cast<std::streamsize>(
                                    amount))) {
                            return {ReadFailed, nullptr};
                        }

                        for (std::size_t offset = 0U;
                             offset < amount;
                             offset += 2U) {
                            const auto raw =
                                static_cast<std::uint16_t>(
                                    static_cast<std::uint32_t>(
                                        chunk[offset]) |
                                    (static_cast<std::uint32_t>(
                                         chunk[offset + 1U])
                                     << 8U));

                            const auto signed_value =
                                raw >= 32768U
                                    ? static_cast<std::int32_t>(
                                          raw) - 65536
                                    : static_cast<std::int32_t>(
                                          raw);

                            audio->samples[sample_index++] =
                                static_cast<float>(
                                    signed_value) /
                                32768.0f;
                        }

                        bytes_left -= amount;
                    }

                    if (!audio->valid()) {
                        return {InvalidAudio, nullptr};
                    }

                    // Validate the rest of the declared RIFF container before
                    // returning decoded audio. A complete PCM chunk alone
                    // does not prove the enclosing file is complete.
                }
                else {
                    if (!skip(input, size)) {
                        return {ReadFailed, nullptr};
                    }
                }

                if ((size & 1U) != 0U &&
                    !skip(input, 1U)) {
                    return {ReadFailed, nullptr};
                }

                remaining -=
                    static_cast<std::uint32_t>(padded);
            }

            if (remaining != 0U || !audio) {
                return {InvalidHeader, nullptr};
            }
            return {None, std::move(audio)};
        }
        catch (const std::bad_alloc&) {
            return {AllocationFailed, nullptr};
        }
        catch (...) {
            return {ReadFailed, nullptr};
        }
    }

    [[nodiscard]] static VoiceStorageError write(
        std::ostream& output,
        const VoiceAudioBuffer& audio)
    {
        using enum VoiceStorageError;

        if (const auto status =
                validate_writable(audio);
            status != None) {
            return status;
        }

        try {
            const auto channels =
                static_cast<std::uint16_t>(
                    audio.channels);

            const auto alignment =
                static_cast<std::uint16_t>(
                    channels * 2U);

            const auto size =
                static_cast<std::uint32_t>(
                    audio.samples.size() * 2U);

            output.write("RIFF", 4);
            write_u32(output, 36U + size);
            output.write("WAVE", 4);

            output.write("fmt ", 4);
            write_u32(output, 16U);
            write_u16(output, 1U);
            write_u16(output, channels);
            write_u32(output, audio.sample_rate);

            write_u32(
                output,
                audio.sample_rate * alignment);

            write_u16(output, alignment);
            write_u16(output, 16U);

            output.write("data", 4);
            write_u32(output, size);

            std::array<unsigned char, 4096> chunk{};
            std::size_t buffered = 0U;

            for (const float sample : audio.samples) {
                const float bounded =
                    (std::clamp)(sample, -1.0f, 1.0f);

                const auto scaled =
                    static_cast<std::int32_t>(
                        std::lround(bounded * 32768.0f));

                const auto clamped = (std::clamp)(
                    scaled,
                    std::int32_t{-32768},
                    std::int32_t{32767});

                const auto encoded =
                    static_cast<std::uint32_t>(clamped);

                chunk[buffered++] =
                    static_cast<unsigned char>(
                        encoded & 0xFFU);
                chunk[buffered++] =
                    static_cast<unsigned char>(
                        (encoded >> 8U) & 0xFFU);

                if (buffered == chunk.size()) {
                    output.write(
                        reinterpret_cast<const char*>(
                            chunk.data()),
                        static_cast<std::streamsize>(
                            buffered));

                    buffered = 0U;
                }
            }

            if (buffered != 0U) {
                output.write(
                    reinterpret_cast<const char*>(
                        chunk.data()),
                    static_cast<std::streamsize>(
                        buffered));
            }

            return output ? None : WriteFailed;
        }
        catch (...) {
            return WriteFailed;
        }
    }

private:
    [[nodiscard]] static bool read_tag(
        std::istream& input,
        std::string_view expected)
    {
        std::array<char, 4> bytes{};

        return static_cast<bool>(
                   input.read(bytes.data(), 4)) &&
               std::string_view(bytes.data(), 4) ==
                   expected;
    }

    [[nodiscard]] static bool read_u16(
        std::istream& input,
        std::uint16_t& value)
    {
        std::array<unsigned char, 2> bytes{};

        if (!input.read(
                reinterpret_cast<char*>(bytes.data()),
                2)) {
            return false;
        }

        value = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(bytes[0]) |
            (static_cast<std::uint32_t>(bytes[1]) << 8U));

        return true;
    }

    [[nodiscard]] static bool read_u32(
        std::istream& input,
        std::uint32_t& value)
    {
        std::array<unsigned char, 4> bytes{};

        if (!input.read(
                reinterpret_cast<char*>(bytes.data()),
                4)) {
            return false;
        }

        value =
            static_cast<std::uint32_t>(bytes[0]) |
            (static_cast<std::uint32_t>(bytes[1]) << 8U) |
            (static_cast<std::uint32_t>(bytes[2]) << 16U) |
            (static_cast<std::uint32_t>(bytes[3]) << 24U);

        return true;
    }

    static void write_u16(
        std::ostream& output,
        std::uint16_t value)
    {
        const std::array<unsigned char, 2> bytes{
            static_cast<unsigned char>(value & 0xFFU),
            static_cast<unsigned char>(
                (value >> 8U) & 0xFFU)
        };

        output.write(
            reinterpret_cast<const char*>(bytes.data()),
            2);
    }

    static void write_u32(
        std::ostream& output,
        std::uint32_t value)
    {
        const std::array<unsigned char, 4> bytes{
            static_cast<unsigned char>(value & 0xFFU),
            static_cast<unsigned char>(
                (value >> 8U) & 0xFFU),
            static_cast<unsigned char>(
                (value >> 16U) & 0xFFU),
            static_cast<unsigned char>(
                (value >> 24U) & 0xFFU)
        };

        output.write(
            reinterpret_cast<const char*>(bytes.data()),
            4);
    }

    [[nodiscard]] static bool skip(
        std::istream& input,
        std::uint32_t count)
    {
        std::array<char, 4096> buffer{};

        while (count != 0U) {
            const auto amount = (std::min)(
                count,
                static_cast<std::uint32_t>(
                    buffer.size()));

            if (!input.read(
                    buffer.data(),
                    static_cast<std::streamsize>(
                        amount))) {
                return false;
            }

            count -= amount;
        }

        return true;
    }
};

// Module 16: Persistent voice asset storage.
//
// Each asset has a deterministic filename:
// voice_1.wav, voice_2.wav, etc.
//
// Calls must be serialized by the project owner.

class VoicePersistentAssetStore final {
public:
    explicit VoicePersistentAssetStore(
        std::filesystem::path directory)
        : directory_(std::move(directory))
    {
    }

    [[nodiscard]] const std::filesystem::path&
    directory() const noexcept
    {
        return directory_;
    }

    [[nodiscard]] std::filesystem::path asset_path(
        VoiceAssetId id) const
    {
        return directory_ /
            ("voice_" + std::to_string(id) + ".wav");
    }

    [[nodiscard]] VoiceStorageError save(
        VoiceAssetId id,
        const VoiceAudioBuffer& audio) const
    {
        using enum VoiceStorageError;
        namespace fs = std::filesystem;

        if (id == 0U) {
            return InvalidId;
        }

        if (directory_.empty()) {
            return InvalidPath;
        }

        if (const auto status =
                VoiceWavStorage::validate_writable(
                    audio);
            status != None) {
            return status;
        }

        std::error_code ec;

        fs::create_directories(directory_, ec);

        if (ec) {
            return InvalidPath;
        }

        const auto path = asset_path(id);

        auto temporary = path;
        temporary += ".tmp";

        // Check directory entries, not their targets. A dangling symlink
        // still occupies the name and must never be followed or replaced.
        const auto occupied = [&ec](const fs::path& entry) {
            const auto status = fs::symlink_status(entry, ec);
            if (ec == std::errc::no_such_file_or_directory) {
                ec.clear();
                return false;
            }
            return status.type() != fs::file_type::not_found;
        };

        const bool final_occupied = occupied(path);
        if (ec) {
            return WriteFailed;
        }
        if (final_occupied) {
            return AlreadyExists;
        }

        if (occupied(temporary) || ec) {
            return WriteFailed;
        }

        VoiceStorageError result = None;

        {
            std::ofstream output(
                temporary,
                std::ios::binary | std::ios::trunc);

            if (!output) {
                return WriteFailed;
            }

            result = VoiceWavStorage::write(
                output, audio);

            output.flush();

            const bool written =
                static_cast<bool>(output);

            output.close();

            if (result == None &&
                (!written || !output)) {
                result = WriteFailed;
            }
        }

        if (result != None) {
            fs::remove(temporary, ec);
            return result;
        }

        {
            std::ifstream verification(
                temporary, std::ios::binary);

            if (!verification ||
                !VoiceWavStorage::read(verification)) {
                verification.close();
                fs::remove(temporary, ec);
                return WriteFailed;
            }
        }

        fs::rename(temporary, path, ec);

        if (ec) {
            // Preserve temporary data for recovery.
            return WriteFailed;
        }

        return None;
    }

    [[nodiscard]] VoiceStorageResult load(
        VoiceAssetId id) const
    {
        using enum VoiceStorageError;

        if (id == 0U) {
            return {InvalidId, nullptr};
        }

        if (directory_.empty()) {
            return {InvalidPath, nullptr};
        }

        const auto path = asset_path(id);
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(path, ec);
        if (ec || status.type() == std::filesystem::file_type::not_found) {
            return {ReadFailed, nullptr};
        }
        // Generated assets are regular local files, never aliases or special
        // files. The project owner supplies a trusted directory and serializes
        // access; this check does not protect against concurrent path swaps.
        if (!std::filesystem::is_regular_file(status)) {
            return {InvalidPath, nullptr};
        }

        std::ifstream input(
            path, std::ios::binary);

        if (!input) {
            return {ReadFailed, nullptr};
        }

        return VoiceWavStorage::read(input);
    }

    [[nodiscard]] VoiceStorageError restore(
        VoiceAssetId id,
        VoiceAssetRegistry& registry) const
    {
        using enum VoiceStorageError;

        auto result = load(id);

        if (!result) {
            return result.error;
        }

        const auto registered =
            registry.register_with_id(
                id, std::move(result.audio));

        if (registered != VoiceAssetError::None) {
            return RegistryRejected;
        }

        return None;
    }

    [[nodiscard]] bool exists(
        VoiceAssetId id) const
    {
        if (id == 0U || directory_.empty()) {
            return false;
        }

        std::error_code ec;

        const auto status = std::filesystem::symlink_status(asset_path(id), ec);
        return !ec && std::filesystem::is_regular_file(status);
    }

private:
    std::filesystem::path directory_;
};

} // namespace mtb::audio
