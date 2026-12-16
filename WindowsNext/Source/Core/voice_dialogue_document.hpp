#pragma once

#include "voice_asset_registry.hpp"

#include <cstdint>
#include <new>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::audio {

// Project metadata contains stable asset IDs, never PCM pointers or samples.
struct VoiceDialogueRecord {
    std::uint64_t line_id = 0U;
    VoiceAssetId asset_id = 0U; // No generated audio attached.
    std::string speaker_id;
    std::string text;
    double start_seconds = 0.0;
    double fallback_duration = 1.0;
    bool operator==(const VoiceDialogueRecord&) const = default;
};

struct VoiceDialogueAssetBinding {
    std::uint64_t line_id = 0U;
    VoiceAssetId asset_id = 0U;
};

using VoiceDialogueDocument = std::vector<VoiceDialogueRecord>;

enum class VoiceDialogueDocumentError : std::uint8_t {
    None,
    CapacityExceeded,
    InvalidBinding,
    MissingBinding,
    MissingAsset,
    InvalidLine,
    AllocationFailed
};

// Calls are serialized by the project owner. The binding table is explicit:
// matching a PCM pointer alone cannot identify which of multiple asset IDs
// sharing one buffer belongs to a dialogue line.
[[nodiscard]] inline VoiceDialogueDocumentError capture_voice_dialogue_document(
    const VoiceDialogueSequence& sequence,
    const VoiceAssetRegistry& registry,
    std::span<const VoiceDialogueAssetBinding> bindings,
    VoiceDialogueDocument& output)
{
    using enum VoiceDialogueDocumentError;
    if (bindings.size() > sequence.size()) return InvalidBinding;
    try {
        std::unordered_map<std::uint64_t, VoiceAssetId> ids;
        ids.reserve(bindings.size());
        for (const auto& binding : bindings) {
            if (binding.line_id == 0U || binding.asset_id == 0U ||
                !ids.emplace(binding.line_id, binding.asset_id).second) {
                return InvalidBinding;
            }
        }

        VoiceDialogueDocument candidate;
        candidate.reserve(sequence.size());
        for (const auto& line : sequence.lines()) {
            if (VoiceDialogueSequence::validate(line) != DialogueError::None)
                return InvalidLine;
            const auto it = ids.find(line.id);
            VoiceAssetId asset_id = 0U;
            if (line.audio) {
                if (it == ids.end()) return MissingBinding;
                asset_id = it->second;
                const auto registered = registry.find(asset_id);
                if (!registered) return MissingAsset;
                if (registered != line.audio) return InvalidBinding;
                ids.erase(it);
            } else if (it != ids.end()) {
                return InvalidBinding;
            }
            candidate.push_back({line.id, asset_id, line.speaker_id, line.text,
                                 line.start_seconds, line.fallback_duration});
        }
        if (!ids.empty()) return InvalidBinding;
        output.swap(candidate);
        return None;
    } catch (const std::bad_alloc&) {
        return AllocationFailed;
    }
}

// Registry entries must already have been restored from the project store.
// A failed record leaves the entire destination sequence unchanged.
[[nodiscard]] inline VoiceDialogueDocumentError restore_voice_dialogue_document(
    const VoiceDialogueDocument& document,
    const VoiceAssetRegistry& registry,
    VoiceDialogueSequence& destination)
{
    using enum VoiceDialogueDocumentError;
    if (document.size() > VoiceDialogueSequence::max_lines)
        return CapacityExceeded;
    try {
        VoiceDialogueSequence candidate;
        if (candidate.reserve(document.size()) != DialogueError::None)
            return AllocationFailed;
        for (const auto& record : document) {
            auto audio = record.asset_id == 0U
                ? nullptr : registry.find(record.asset_id);
            if (record.asset_id != 0U && !audio) return MissingAsset;
            DialogueLine line{record.line_id, record.speaker_id, record.text,
                              record.start_seconds, record.fallback_duration,
                              std::move(audio)};
            const auto result = candidate.add(std::move(line));
            if (result == DialogueError::AllocationFailed) return AllocationFailed;
            if (result != DialogueError::None) return InvalidLine;
        }
        destination = std::move(candidate);
        return None;
    } catch (const std::bad_alloc&) {
        return AllocationFailed;
    }
}

} // namespace mtb::audio
