#pragma once

#include "audio_asset_importer.hpp"
#include "dialogue_playback_controller.hpp"
#include "sim_make_asset_catalog.hpp"
#include "voice_audio_buffer.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <limits>
#include <string>
#include <vector>

namespace mtb::audio {

// Loads project-local WAV voice assets referenced by AssetCatalog. Decoded
// PCM is returned immutable and shared-owned for safe mixer playback.
class ProjectWavDialogueAudioSource final : public DialogueAudioSource {
    std::filesystem::path root_;
    const sim_make::AssetCatalog* catalog_ = nullptr;
    sim_make::EngineId engine_ = sim_make::EngineId::Fighting;
    std::size_t max_samples_ = VoiceAudioBuffer::max_samples;

    static bool within_root(const std::filesystem::path& candidate,
                            const std::filesystem::path& root)
    {
        const auto relative = candidate.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) return false;
        const auto first = relative.begin();
        return first != relative.end() &&
               *first != std::filesystem::path("..");
    }

public:
    ProjectWavDialogueAudioSource(
        const std::filesystem::path& project_root,
        const sim_make::AssetCatalog& catalog,
        sim_make::EngineId engine,
        std::size_t max_samples = VoiceAudioBuffer::max_samples)
        : catalog_(&catalog), engine_(engine), max_samples_(max_samples)
    {
        if (project_root.empty() || !project_root.is_absolute() ||
            max_samples_ == 0U ||
            max_samples_ > VoiceAudioBuffer::max_samples) {
            return;
        }
        try {
            root_ = std::filesystem::weakly_canonical(project_root);
        } catch (...) {
            root_.clear();
        }
    }

    bool ready() const noexcept
    {
        return !root_.empty() && catalog_ != nullptr;
    }

    std::shared_ptr<const VoiceAudioBuffer> load_voice(
        std::uint64_t voice_asset_id) override
    {
        namespace fs = std::filesystem;
        if (!ready() || voice_asset_id == 0U) return {};

        const auto* asset = catalog_->find(voice_asset_id);
        if (!asset || asset->engine != engine_ ||
            asset->kind != sim_make::AssetKind::Audio ||
            asset->state != sim_make::AssetState::Imported ||
            asset->relative_source.empty()) {
            return {};
        }

        try {
            const fs::path relative(asset->relative_source);
            if (relative.is_absolute() || relative.has_root_name() ||
                relative.has_root_directory()) {
                return {};
            }

            const auto candidate = root_ / relative;
            const auto canonical = fs::canonical(candidate);
            if (!within_root(canonical, root_) ||
                !fs::is_regular_file(canonical) ||
                canonical.extension() != ".wav") {
                return {};
            }

            const auto file_size = fs::file_size(canonical);
            const auto byte_limit =
                static_cast<std::uint64_t>(max_samples_) * 4ULL +
                1024ULL * 1024ULL;
            if (file_size == 0U || file_size > byte_limit ||
                file_size > static_cast<std::uint64_t>(
                    (std::numeric_limits<std::size_t>::max)())) {
                return {};
            }

            std::ifstream input(canonical, std::ios::binary);
            if (!input) return {};
            std::vector<std::uint8_t> bytes(
                static_cast<std::size_t>(file_size));
            input.read(reinterpret_cast<char*>(bytes.data()),
                       static_cast<std::streamsize>(bytes.size()));
            if (!input || input.peek() != std::char_traits<char>::eof()) {
                return {};
            }

            const auto imported = AudioAssetImporter::import_bytes(
                canonical.filename().string(), bytes, max_samples_);
            if (!imported ||
                imported.asset.decoded.format.channels > 2U ||
                imported.asset.decoded.format.channels == 0U) {
                return {};
            }

            auto decoded = std::make_shared<VoiceAudioBuffer>();
            decoded->sample_rate =
                imported.asset.decoded.format.sample_rate;
            decoded->channels =
                imported.asset.decoded.format.channels;
            decoded->samples = imported.asset.decoded.samples;
            if (!decoded->valid()) return {};
            return decoded;
        } catch (...) {
            return {};
        }
    }
};

} // namespace mtb::audio
