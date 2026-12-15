#pragma once

#include "../AppShell/atomic_file.hpp"
#include "sim_make_asset_catalog.hpp"
#include "voice_audio_buffer.hpp"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>

namespace mtb::audio {

// Persists generated speech as IEEE-float WAV inside the project and registers
// it as a shared AssetCatalog audio asset. Existing IDs/files are never
// overwritten. The returned catalog record is published only after the file
// has been completely written and renamed into place.
class VoiceAssetStore final {
    static bool path_is_within(const std::filesystem::path& candidate,
                               const std::filesystem::path& root)
    {
        const auto relative = candidate.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) {
            return false;
        }
        const auto first = relative.begin();
        return first != relative.end() &&
               *first != std::filesystem::path("..");
    }

    static void write_u16(std::ostream& out, std::uint16_t value)
    {
        out.put(static_cast<char>(value & 0xffU));
        out.put(static_cast<char>((value >> 8U) & 0xffU));
    }

    static void write_u32(std::ostream& out, std::uint32_t value)
    {
        for (unsigned shift = 0; shift < 32U; shift += 8U) {
            out.put(static_cast<char>((value >> shift) & 0xffU));
        }
    }

    static std::string content_hash(const VoiceAudioBuffer& audio)
    {
        // FNV-1a is a deterministic catalog fingerprint, not a security hash.
        std::uint64_t hash = 14695981039346656037ULL;
        for (const float sample : audio.samples) {
            std::uint32_t bits = 0;
            static_assert(sizeof(bits) == sizeof(sample),
                          "float32 WAV requires 32-bit float");
            std::memcpy(&bits, &sample, sizeof(bits));
            for (unsigned shift = 0; shift < 32U; shift += 8U) {
                hash ^= static_cast<std::uint8_t>(bits >> shift);
                hash *= 1099511628211ULL;
            }
        }
        std::ostringstream result;
        result << "fnv1a64:" << std::hex << std::setw(16)
               << std::setfill('0') << hash;
        return result.str();
    }

    static bool write_float_wav(const std::filesystem::path& path,
                                const VoiceAudioBuffer& audio)
    {
        const auto data_size =
            static_cast<std::uint64_t>(audio.samples.size()) * 4ULL;
        if (data_size > 0xffffffffULL - 36ULL) {
            return false;
        }

        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }

        out.write("RIFF", 4);
        write_u32(out, static_cast<std::uint32_t>(36ULL + data_size));
        out.write("WAVE", 4);
        out.write("fmt ", 4);
        write_u32(out, 16U);
        write_u16(out, 3U); // WAVE_FORMAT_IEEE_FLOAT
        write_u16(out, static_cast<std::uint16_t>(audio.channels));
        write_u32(out, audio.sample_rate);
        write_u32(out, audio.sample_rate * audio.channels * 4U);
        write_u16(out, static_cast<std::uint16_t>(audio.channels * 4U));
        write_u16(out, 32U);
        out.write("data", 4);
        write_u32(out, static_cast<std::uint32_t>(data_size));

        for (const float sample : audio.samples) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &sample, sizeof(bits));
            write_u32(out, bits);
        }
        out.flush();
        return static_cast<bool>(out);
    }

public:
    static bool save(const std::filesystem::path& project_root,
                    std::uint64_t asset_id,
                    const std::string& logical_name,
                    sim_make::EngineId engine,
                    const VoiceAudioBuffer& audio,
                    sim_make::AssetCatalog& catalog)
    {
        namespace fs = std::filesystem;
        if (project_root.empty() || !project_root.is_absolute() ||
            asset_id == 0U || logical_name.empty() ||
            logical_name.size() > 128U || !audio.valid() ||
            catalog.find(asset_id) != nullptr) {
            return false;
        }

        const std::uint64_t data_size =
            static_cast<std::uint64_t>(audio.samples.size()) * 4ULL;
        if (data_size > 0xffffffffULL - 36ULL ||
            audio.sample_rate >
                (std::numeric_limits<std::uint32_t>::max)() /
                    (audio.channels * 4U)) {
            return false;
        }

        try {
            const auto root = fs::weakly_canonical(project_root);
            const auto relative =
                fs::path("Assets") / "Audio" / "Voice" /
                ("voice_" + std::to_string(asset_id) + ".wav");
            const auto folder = root / relative.parent_path();
            fs::create_directories(folder);

            // Do not follow a project asset-folder symlink outside the
            // canonical project root.
            const auto canonical_folder = fs::weakly_canonical(folder);
            if (!path_is_within(canonical_folder, root)) {
                return false;
            }

            const auto target = canonical_folder / relative.filename();
            const auto target_status = fs::symlink_status(target);
            if (target_status.type() != fs::file_type::not_found) {
                return false;
            }

            const auto writer = [&audio](const fs::path& temporary) {
                return write_float_wav(temporary, audio);
            };
            const auto rename_new_file = [](const fs::path& temporary,
                                            const fs::path& destination) {
                std::error_code error;
                if (fs::exists(destination, error) || error) {
                    return false;
                }
                fs::rename(temporary, destination, error);
                return !error;
            };

            if (!mtb::app::save_atomically(target, writer, rename_new_file)) {
                return false;
            }

            sim_make::AssetRecord record;
            record.id = asset_id;
            record.engine = engine;
            record.kind = sim_make::AssetKind::Audio;
            record.logical_name = logical_name;
            record.relative_source = relative.generic_string();
            record.content_hash = content_hash(audio);
            record.state = sim_make::AssetState::Imported;

            if (!catalog.add(record)) {
                std::error_code error;
                fs::remove(target, error);
                return false;
            }
            return true;
        } catch (...) {
            return false;
        }
    }
};

} // namespace mtb::audio
