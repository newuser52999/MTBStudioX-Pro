#include "../Source/Core/voice_audio_storage.hpp"

#include <chrono>
#include <cstdlib>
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
        ("mtb_voice_paths_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    const Cleanup cleanup{root};
    VoicePersistentAssetStore store(root / "primary");
    VoiceAudioBuffer audio;
    audio.sample_rate = 24000U;
    audio.channels = 1U;
    audio.samples = {0.0f, 0.25f, -0.25f, 0.0f};
    if (store.save(1U, audio) != VoiceStorageError::None ||
        !store.load(1U) ||
        store.save(1U, audio) != VoiceStorageError::AlreadyExists) return 2;

    const auto target = root / "missing-target.wav";
    auto temporary = store.asset_path(2U);
    temporary += ".tmp";
    std::error_code ec;
    fs::create_symlink(target, temporary, ec);
    if (ec) {
        std::cout << "SKIP symlink cases: " << ec.message() << '\n';
        return 77;
    }
    if (store.save(2U, audio) != VoiceStorageError::WriteFailed ||
        fs::exists(target) || !fs::is_symlink(temporary) ||
        fs::exists(store.asset_path(2U))) {
        std::cerr << "dangling temporary link followed or moved\n";
        return 3;
    }
    fs::create_symlink(target, store.asset_path(3U));
    if (store.save(3U, audio) != VoiceStorageError::AlreadyExists ||
        fs::exists(target) || !fs::is_symlink(store.asset_path(3U))) {
        std::cerr << "dangling final link replaced\n";
        return 4;
    }
    const auto outside_store = root / "separate";
    if (!fs::create_directory(outside_store)) return 5;
    VoicePersistentAssetStore separate(outside_store);
    if (separate.save(7U, audio) != VoiceStorageError::None) return 5;
    fs::create_symlink(separate.asset_path(7U), store.asset_path(4U));
    if (store.exists(4U) || store.load(4U)) {
        std::cerr << "generated voice loader followed an asset symlink\n";
        return 6;
    }
    VoiceAssetRegistry registry;
    if (store.restore(4U, registry) == VoiceStorageError::None ||
        registry.size() != 0U || !fs::is_symlink(store.asset_path(4U))) return 7;
    if (store.exists(3U) || store.load(3U)) return 8;
    if (!fs::create_directory(store.asset_path(5U)) ||
        store.exists(5U) || store.load(5U)) return 9;
    if (!store.exists(1U) || !store.load(1U) ||
        store.load(99U).error != VoiceStorageError::ReadFailed) return 10;
    return 0;
}
