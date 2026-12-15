#include "../Source/Core/voice_asset_store.hpp"
#include "../Source/Core/wav_decoder.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::audio;
    using namespace mtb::sim_make;

    const auto root = fs::temp_directory_path() /
        ("mtb_voice_store_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));

    if (!fs::create_directories(root)) {
        return 1;
    }

    struct Cleanup {
        fs::path path;
        ~Cleanup()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{root};

    VoiceAudioBuffer audio;
    audio.sample_rate = 48'000U;
    audio.channels = 2U;
    audio.samples = {0.0f, 0.25f, -0.5f, 1.0f};

    AssetCatalog catalog;
    if (!VoiceAssetStore::save(root, 501U, "Narrator", EngineId::Fighting,
                               audio, catalog)) {
        return 2;
    }

    const auto* asset = catalog.find(501U);
    if (!asset || asset->kind != AssetKind::Audio ||
        asset->state != AssetState::Imported ||
        asset->engine != EngineId::Fighting ||
        asset->logical_name != "Narrator" ||
        asset->relative_source !=
            "Assets/Audio/Voice/voice_501.wav" ||
        asset->content_hash.empty()) {
        return 3;
    }

    const auto wav_path = root / fs::path(asset->relative_source);
    if (!fs::is_regular_file(wav_path)) {
        return 4;
    }

    std::ifstream input(wav_path, std::ios::binary);
    std::vector<std::uint8_t> bytes(
        (std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    if (!input || bytes.size() != 60U) {
        return 5;
    }

    DecodedWav decoded;
    if (!decode_wav(bytes, decoded) || decoded.format.sample_rate != 48'000U ||
        decoded.format.channels != 2U || decoded.samples != audio.samples) {
        return 6;
    }

    // A duplicate ID/path must not overwrite the existing audio or catalog.
    const auto before = bytes;
    if (VoiceAssetStore::save(root, 501U, "Replacement",
                              EngineId::Fighting, audio, catalog)) {
        return 7;
    }
    std::ifstream after_input(wav_path, std::ios::binary);
    const std::vector<std::uint8_t> after(
        (std::istreambuf_iterator<char>(after_input)),
        std::istreambuf_iterator<char>());
    if (after != before || catalog.find(501U)->logical_name != "Narrator") {
        return 8;
    }

    // An invalid buffer must not create a file or catalog entry.
    VoiceAudioBuffer invalid;
    if (VoiceAssetStore::save(root, 502U, "Invalid", EngineId::Fighting,
                              invalid, catalog) ||
        catalog.find(502U) != nullptr ||
        fs::exists(root / "Assets/Audio/Voice/voice_502.wav")) {
        return 9;
    }

    // Invalid catalog identity must roll back the just-written file.
    if (VoiceAssetStore::save(root, 501U, "Duplicate", EngineId::Fighting,
                              audio, catalog) ||
        catalog.count(EngineId::Fighting) != 1U) {
        return 10;
    }

    // A project Assets symlink must not let generated voice files escape
    // into a directory outside the project. Skip only when the host refuses
    // to create directory symlinks (for example, unprivileged Windows).
    const auto linked_project = root / "linked-project";
    const auto outside_assets = root / "outside-assets";
    fs::create_directories(linked_project);
    fs::create_directories(outside_assets);
    std::error_code symlink_error;
    fs::create_directory_symlink(outside_assets,
                                 linked_project / "Assets",
                                 symlink_error);
    if (!symlink_error) {
        if (VoiceAssetStore::save(linked_project, 503U, "Escaping",
                                  EngineId::Fighting, audio, catalog) ||
            catalog.find(503U) != nullptr ||
            fs::exists(outside_assets / "Audio/Voice/voice_503.wav")) {
            return 11;
        }
    }

    return 0;
}
