#include "../Source/Core/voice_dialogue_project_stream.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <sstream>
#include <string>
#include <streambuf>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace mtb::audio;
using enum VoiceDialogueProjectError;

struct Cleanup {
    fs::path path;
    ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); }
};

struct FailingBuffer : std::streambuf {
    std::streamsize xsputn(const char*, std::streamsize) override {
        throw std::runtime_error("write");
    }
    std::streamsize xsgetn(char*, std::streamsize) override {
        throw std::runtime_error("read");
    }
};

int main() {
    const auto root = fs::temp_directory_path() /
        ("mtb_voice_project_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    const Cleanup cleanup{root};
    const VoicePersistentAssetStore store(root / "Voice");
    auto pcm = std::make_shared<VoiceAudioBuffer>();
    pcm->sample_rate = 8000U;
    pcm->samples.assign(4000U, 0.25f);
    if (store.save(7U, *pcm) != VoiceStorageError::None ||
        store.save(8U, *pcm) != VoiceStorageError::None) return 2;
    VoiceAssetRegistry live_assets;
    if (live_assets.register_with_id(7U, pcm) != VoiceAssetError::None ||
        live_assets.register_with_id(8U, pcm) != VoiceAssetError::None) return 3;
    VoiceDialogueSequence live_sequence;
    if (live_sequence.add({1U, "Hero", "First", 0.0, 1.0, pcm}) != DialogueError::None ||
        live_sequence.add({2U, "Hero", "Again", 1.0, 1.0, pcm}) != DialogueError::None ||
        live_sequence.add({3U, "Voice", "Second", 2.0, 1.0, pcm}) != DialogueError::None ||
        live_sequence.add({4U, "Narrator", "Subtitle", 3.0, 0.5, nullptr}) != DialogueError::None)
        return 4;
    const std::array<VoiceDialogueAssetBinding, 3> bindings{{{1U,7U},{2U,7U},{3U,8U}}};
    const auto file = root / "dialogue.mtvd";
    {
        std::ofstream out(file, std::ios::binary);
        if (!write_voice_dialogue_metadata(out, live_sequence, live_assets, bindings)) return 5;
        out.close();
        if (!out) return 5;
    }
    std::unique_ptr<VoiceDialogueProjectState> restored;
    {
        std::ifstream in(file, std::ios::binary);
        // Normal EOF is handled even when failbit exceptions are enabled.
        in.exceptions(std::ios::badbit | std::ios::failbit);
        if (!stage_voice_dialogue_project(in, store, restored)) return 6;
    }
    if (!restored || restored->assets.size() != 2U || restored->sequence.size() != 4U ||
        restored->bindings.size() != 3U || restored->sequence.duration_seconds() != 3.5 ||
        restored->sequence.find(1U)->audio != restored->sequence.find(2U)->audio ||
        restored->sequence.find(1U)->audio == restored->sequence.find(3U)->audio ||
        restored->sequence.find(4U)->audio) return 7;
    const auto sample = restored->sequence.find(1U)->audio->samples[0];
    if (sample < 0.249f || sample > 0.251f) return 8;
    std::ostringstream original(std::ios::binary);
    if (!write_voice_dialogue_metadata(original, restored->sequence, restored->assets,
                                       restored->bindings)) return 9;
    const auto saved = original.str();
    const auto* initial = restored.get();

    // Malformed metadata or a missing second WAV must not replace a live state.
    {
        std::istringstream damaged(saved.substr(0U, saved.size() - 1U), std::ios::binary);
        if (stage_voice_dialogue_project(damaged, store, restored).error != CodecRejected ||
            restored.get() != initial) return 10;
    }
    if (!fs::remove(store.asset_path(8U))) return 11;
    {
        std::istringstream missing(saved, std::ios::binary);
        const auto failed = stage_voice_dialogue_project(missing, store, restored);
        if (failed.error != AssetRejected || failed.asset_id != 8U ||
            restored.get() != initial || restored->sequence.size() != 4U) return 12;
    }

    // Codec accepts metadata for attached lines before PCM duration is known.
    // A bad actual timing is rejected during registry-backed project staging.
    VoiceDialogueDocument invalid{{5U, 7U, "Hero", "Too late", 86399.9, 1.0}};
    VoiceDialogueDocumentCodec::Bytes invalid_bytes;
    if (VoiceDialogueDocumentCodec::encode(invalid, invalid_bytes) != VoiceDialogueCodecError::None)
        return 13;
    std::istringstream invalid_stream(
        std::string(reinterpret_cast<const char*>(invalid_bytes.data()), invalid_bytes.size()),
        std::ios::binary);
    if (stage_voice_dialogue_project(invalid_stream, store, restored).error != DocumentRejected ||
        restored.get() != initial) return 14;

    std::ostringstream refused(std::ios::binary);
    if (write_voice_dialogue_metadata(refused, live_sequence, live_assets, {}).error !=
        DocumentRejected || !refused.str().empty()) return 15;
    refused.setstate(std::ios::badbit);
    if (write_voice_dialogue_metadata(refused, live_sequence, live_assets, bindings).error !=
        WriteFailed) return 16;
    std::istringstream unreadable(saved, std::ios::binary);
    unreadable.setstate(std::ios::badbit);
    if (stage_voice_dialogue_project(unreadable, store, restored).error != ReadFailed ||
        restored.get() != initial) return 17;

    FailingBuffer buffer;
    std::ostream failing_output(&buffer);
    failing_output.exceptions(std::ios::badbit);
    if (write_voice_dialogue_metadata(failing_output, live_sequence, live_assets, bindings).error
        != WriteFailed) return 20;
    std::istream failing_input(&buffer);
    failing_input.exceptions(std::ios::badbit);
    if (stage_voice_dialogue_project(failing_input, store, restored).error != ReadFailed ||
        restored.get() != initial) return 21;

    // Empty metadata replaces a prior state only on successful decode.
    std::ostringstream empty(std::ios::binary);
    VoiceDialogueSequence empty_sequence;
    if (!write_voice_dialogue_metadata(empty, empty_sequence, live_assets, {})) return 18;
    std::istringstream empty_stream(empty.str(), std::ios::binary);
    if (!stage_voice_dialogue_project(empty_stream, store, restored) ||
        !restored->sequence.empty() || restored->assets.size() != 0U) return 19;
    return 0;
}
