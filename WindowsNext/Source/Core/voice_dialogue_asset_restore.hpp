#pragma once

#include "voice_audio_storage.hpp"

#include <cmath>
#include <cstdint>
#include <utility>

namespace mtb::audio {

enum class VoiceDialogueRestoreError : std::uint8_t {
    None,
    StorageRejected,
    DialogueNotFound,
    DialogueRejected,
    RegistryRejected
};

struct VoiceDialogueRestoreResult {
    VoiceDialogueRestoreError error = VoiceDialogueRestoreError::None;
    VoiceStorageError storage_error = VoiceStorageError::None;
    VoiceAssetError asset_error = VoiceAssetError::None;
    DialogueError dialogue_error = DialogueError::None;

    [[nodiscard]] explicit operator bool() const noexcept {
        return error == VoiceDialogueRestoreError::None;
    }
};

// The project owner serializes registry, sequence and store mutations during
// restore. This restores a new registry entry, not an existing asset binding.
// The caller supplies the persisted IDs from its project document.
[[nodiscard]] inline VoiceDialogueRestoreResult restore_dialogue_asset(
    const VoicePersistentAssetStore& store,
    VoiceAssetRegistry& registry,
    VoiceDialogueSequence& sequence,
    VoiceAssetId asset_id,
    std::uint64_t dialogue_id)
{
    using enum VoiceDialogueRestoreError;
    const auto* line = sequence.find(dialogue_id);
    if (!line) {
        return {DialogueNotFound, VoiceStorageError::None,
                VoiceAssetError::None, DialogueError::NotFound};
    }

    auto loaded = store.load(asset_id);
    if (!loaded) {
        return {StorageRejected, loaded.error};
    }

    // Use the same timing invariant as attach_audio before consuming an ID.
    const double end = line->start_seconds + loaded.audio->duration_seconds();
    if (!std::isfinite(end) || end <= line->start_seconds ||
        end > VoiceDialogueSequence::max_timeline_seconds) {
        return {DialogueRejected, VoiceStorageError::None,
                VoiceAssetError::None, DialogueError::InvalidTiming};
    }

    const auto registered = registry.register_with_id(asset_id, loaded.audio);
    if (registered != VoiceAssetError::None) {
        return {RegistryRejected, VoiceStorageError::None, registered};
    }

    const auto attached = sequence.attach_audio(dialogue_id, std::move(loaded.audio));
    if (attached != DialogueError::None) {
        // Defensive rollback; unreachable when the owner follows the
        // serialization contract and the validated buffer remains immutable.
        (void)registry.remove(asset_id);
        return {DialogueRejected, VoiceStorageError::None,
                VoiceAssetError::None, attached};
    }
    return {};
}

} // namespace mtb::audio
