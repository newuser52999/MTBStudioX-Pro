#include "../Source/Core/project_wav_dialogue_audio_source.hpp"
#include "../Source/Core/voice_asset_store.hpp"

#include <chrono>
#include <filesystem>
#include <memory>

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::audio;
    using namespace mtb::sim_make;

    const auto root = fs::temp_directory_path() /
        ("mtb_project_voice_source_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directories(root)) return 1;

    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{root};

    AssetCatalog catalog;
    VoiceAudioBuffer original;
    original.sample_rate = 48000U;
    original.channels = 2U;
    original.samples = {0.0f, 0.25f, -0.5f, 1.0f};

    if (!VoiceAssetStore::save(root, 501U, "Narrator",
                               EngineId::Fighting, original, catalog)) {
        return 2;
    }

    if (!catalog.add({502U, EngineId::Platformer, AssetKind::Audio,
                      "Other engine", "Assets/Audio/Voice/voice_501.wav",
                      "other-hash", AssetState::Imported})) {
        return 3;
    }

    ProjectWavDialogueAudioSource source(root, catalog, EngineId::Fighting);
    if (!source.ready()) return 4;

    const auto decoded = source.load_voice(501U);
    if (!decoded || !decoded->valid() ||
        decoded->sample_rate != original.sample_rate ||
        decoded->channels != original.channels ||
        decoded->samples != original.samples) {
        return 5;
    }

    // The decoded buffer is immutable/shared-owned for the mixer adapter.
    std::weak_ptr<const VoiceAudioBuffer> weak = decoded;
    const auto retained = decoded;
    if (weak.expired() || retained->duration_seconds() <= 0.0) return 6;

    if (source.load_voice(0U) || source.load_voice(999U) ||
        source.load_voice(502U)) {
        return 7;
    }

    ProjectWavDialogueAudioSource bounded(
        root, catalog, EngineId::Fighting, 1U);
    if (!bounded.ready() || bounded.load_voice(501U)) return 8;

    ProjectWavDialogueAudioSource wrong_root(
        root / "missing-project", catalog, EngineId::Fighting);
    if (!wrong_root.load_voice(501U)) {
        // A missing asset root is allowed to construct, but must fail closed.
    } else {
        return 9;
    }

    // Catalog paths are validated, but the source also rejects filesystem
    // symlinks that resolve outside the canonical project root.
    const auto outside = root.parent_path() /
        (root.filename().string() + "_outside");
    fs::create_directories(outside);
    struct OutsideCleanup {
        fs::path path;
        ~OutsideCleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } outside_cleanup{outside};

    std::error_code symlink_error;
    fs::create_directory_symlink(outside, root / "Escape", symlink_error);
    if (!symlink_error) {
        AssetCatalog escaped_catalog;
        if (!escaped_catalog.add({601U, EngineId::Fighting, AssetKind::Audio,
                                  "Escaped", "Escape/voice.wav",
                                  "escape-hash", AssetState::Imported})) {
            return 10;
        }
        ProjectWavDialogueAudioSource escaped(
            root, escaped_catalog, EngineId::Fighting);
        if (escaped.load_voice(601U)) return 11;
    }

    return 0;
}
