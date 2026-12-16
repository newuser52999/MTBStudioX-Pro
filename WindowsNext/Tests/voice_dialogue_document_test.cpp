#include "../Source/Core/voice_dialogue_document.hpp"

#include <array>
#include <memory>

using namespace mtb::audio;
using enum VoiceDialogueDocumentError;

int main() {
    auto pcm = std::make_shared<VoiceAudioBuffer>();
    pcm->sample_rate = 8000U;
    pcm->channels = 1U;
    pcm->samples.assign(8000U, 0.25f);
    VoiceAssetRegistry registry;
    if (registry.register_with_id(7U, pcm) != VoiceAssetError::None ||
        registry.register_with_id(8U, pcm) != VoiceAssetError::None) return 1;

    VoiceDialogueSequence sequence;
    if (sequence.add({3U, "npc", "Third", 2.0, 1.0, pcm}) != DialogueError::None ||
        sequence.add({1U, "npc", "First", 0.0, 1.0, pcm}) != DialogueError::None ||
        sequence.add({2U, "npc", "Subtitles", 1.0, 0.5, nullptr}) != DialogueError::None)
        return 2;

    const std::array<VoiceDialogueAssetBinding, 2> binding{{{1U, 7U}, {3U, 8U}}};
    VoiceDialogueDocument doc;
    if (capture_voice_dialogue_document(sequence, registry, binding, doc) != None ||
        doc.size() != 3U || doc[0].line_id != 1U || doc[0].asset_id != 7U ||
        doc[1].asset_id != 0U || doc[2].asset_id != 8U) return 3;
    const auto saved = doc;

    const std::array<VoiceDialogueAssetBinding, 1> incomplete{{{1U, 7U}}};
    if (capture_voice_dialogue_document(sequence, registry, incomplete, doc) !=
            MissingBinding || doc != saved) return 4;
    auto duplicate = binding;
    duplicate[1].line_id = 1U;
    if (capture_voice_dialogue_document(sequence, registry, duplicate, doc) !=
            InvalidBinding || doc != saved) return 5;
    auto missing = binding;
    missing[1].asset_id = 99U;
    if (capture_voice_dialogue_document(sequence, registry, missing, doc) !=
            MissingAsset || doc != saved) return 6;

    auto different = std::make_shared<VoiceAudioBuffer>(*pcm);
    if (registry.register_with_id(11U, different) != VoiceAssetError::None)
        return 13;
    auto wrong_buffer = binding;
    wrong_buffer[1].asset_id = 11U;
    if (capture_voice_dialogue_document(sequence, registry, wrong_buffer, doc) !=
            InvalidBinding || doc != saved) return 14;

    VoiceDialogueSequence restored;
    if (restore_voice_dialogue_document(doc, registry, restored) != None ||
        restored.size() != 3U || restored.find(1U)->audio != pcm ||
        restored.find(2U)->audio || restored.find(3U)->audio != pcm ||
        restored.duration_seconds() != 3.0) return 7;
    auto invalid = saved;
    invalid[2].asset_id = 99U;
    if (restore_voice_dialogue_document(invalid, registry, restored) != MissingAsset ||
        restored.size() != 3U || restored.find(3U)->audio != pcm) return 8;
    invalid = saved;
    invalid[2].line_id = 1U;
    if (restore_voice_dialogue_document(invalid, registry, restored) != InvalidLine ||
        restored.size() != 3U || restored.find(3U)->audio != pcm) return 9;
    invalid = saved;
    invalid[2].start_seconds = 86399.5;
    if (restore_voice_dialogue_document(invalid, registry, restored) != InvalidLine ||
        restored.duration_seconds() != 3.0) return 10;
    VoiceDialogueDocument oversized(VoiceDialogueSequence::max_lines + 1U);
    if (restore_voice_dialogue_document(oversized, registry, restored) != CapacityExceeded ||
        restored.size() != 3U) return 11;
    VoiceDialogueDocument roundtrip;
    if (capture_voice_dialogue_document(restored, registry, binding, roundtrip) != None ||
        roundtrip != saved) return 12;
    if (restore_voice_dialogue_document({}, registry, restored) != None ||
        !restored.empty()) return 15;
    return 0;
}
