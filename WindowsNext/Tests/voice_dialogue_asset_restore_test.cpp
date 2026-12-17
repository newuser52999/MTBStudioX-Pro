#include "../Source/Core/voice_dialogue_asset_restore.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
using namespace mtb::audio;

struct Cleanup {
    fs::path path;
    ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); }
};

int main() {
    const auto root = fs::temp_directory_path() /
        ("mtb_voice_restore_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    const Cleanup cleanup{root};
    VoicePersistentAssetStore store(root);
    VoiceAssetRegistry registry;
    VoiceDialogueSequence sequence;

    auto audio = std::make_shared<VoiceAudioBuffer>();
    audio->sample_rate = 8000U;
    audio->channels = 1U;
    audio->samples.assign(8000U, 0.25f);
    if (store.save(9U, *audio) != VoiceStorageError::None ||
        store.save(10U, *audio) != VoiceStorageError::None) return 2;

    DialogueLine first;
    first.id = 1U; first.speaker_id = "npc"; first.text = "Hello";
    if (sequence.add(first) != DialogueError::None) return 3;
    DialogueLine late = first;
    late.id = 2U; late.start_seconds = 86399.75; late.fallback_duration = 0.25;
    if (sequence.add(late) != DialogueError::None) return 4;

    if (restore_dialogue_asset(store, registry, sequence, 9U, 99U).error !=
            VoiceDialogueRestoreError::DialogueNotFound || registry.size() != 0U)
        return 5;
    if (restore_dialogue_asset(store, registry, sequence, 99U, 1U).error !=
            VoiceDialogueRestoreError::StorageRejected ||
        registry.size() != 0U || sequence.find(1U)->audio) return 6;
    if (restore_dialogue_asset(store, registry, sequence, 9U, 2U).error !=
            VoiceDialogueRestoreError::DialogueRejected ||
        registry.size() != 0U || sequence.find(2U)->audio) return 7;

    // Failed restores neither allocate IDs nor alter the timeline.
    const auto fresh = registry.register_audio(audio);
    if (!fresh || fresh.id != 1U || !registry.remove(fresh.id)) return 8;
    if (!restore_dialogue_asset(store, registry, sequence, 9U, 1U)) return 9;
    const auto bound = registry.find(9U);
    if (!bound || sequence.find(1U)->audio != bound ||
        bound->samples != audio->samples || sequence.find(1U)->duration_seconds() != 1.0)
        return 10;

    // A duplicate asset may not replace the live binding or consume bytes.
    const auto bytes = registry.used_bytes();
    const auto duplicate = restore_dialogue_asset(store, registry, sequence, 9U, 1U);
    if (duplicate.error != VoiceDialogueRestoreError::RegistryRejected ||
        duplicate.asset_error != VoiceAssetError::DuplicateId ||
        registry.used_bytes() != bytes || registry.size() != 1U ||
        sequence.find(1U)->audio != bound) return 11;
    if (restore_dialogue_asset(store, registry, sequence, 10U, 2U).error !=
            VoiceDialogueRestoreError::DialogueRejected ||
        registry.size() != 1U || sequence.find(1U)->audio != bound) return 12;
    return 0;
}
