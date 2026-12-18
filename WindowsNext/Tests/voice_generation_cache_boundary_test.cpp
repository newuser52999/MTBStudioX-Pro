#include "../Source/Core/voice_generation_cache.hpp"

#include <cstdlib>
#include <memory>

namespace {
using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;

std::shared_ptr<const VoiceAudioBuffer> audio(std::size_t count) {
    auto result = std::make_shared<VoiceAudioBuffer>();
    result->sample_rate = 24'000U;
    result->channels = 1U;
    result->samples.assign(count, 0.25f);
    return result;
}
} // namespace

int main() {
    using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;
    SpeechRequest request;
    request.text = "ab";
    request.voice_id = "c";
    const auto base = VoiceGenerationCache::make_key(request, "local");
    request.text = "a";
    request.voice_id = "bc";
    if (base == VoiceGenerationCache::make_key(request, "local"))
        return EXIT_FAILURE;
    request.text = "ab";
    request.voice_id = "c";
    if (base == VoiceGenerationCache::make_key(request, "other"))
        return EXIT_FAILURE;
    request.allow_online = true;
    if (base == VoiceGenerationCache::make_key(request, "local"))
        return EXIT_FAILURE;
    request.allow_online = false;
    request.pitch_semitones = -0.0f;
    if (base != VoiceGenerationCache::make_key(request, "local"))
        return EXIT_FAILURE;

    VoiceGenerationCache cache(2U, 4U * sizeof(float));
    const auto small = audio(2U);
    const auto larger = audio(3U);
    const auto oversized = audio(5U);
    if (cache.insert("a", small) != VoiceCacheError::None ||
        cache.insert("b", small) != VoiceCacheError::None ||
        cache.find("a") != small ||
        cache.insert("c", small) != VoiceCacheError::None ||
        cache.contains("b") || !cache.contains("a") || !cache.contains("c"))
        return EXIT_FAILURE;
    if (cache.insert("a", larger) != VoiceCacheError::None ||
        cache.size() != 1U || cache.contains("c") ||
        cache.peek("a") != larger || cache.used_bytes() != larger->byte_size())
        return EXIT_FAILURE;
    if (cache.insert("a", oversized) != VoiceCacheError::EntryTooLarge ||
        cache.peek("a") != larger || cache.used_bytes() != larger->byte_size())
        return EXIT_FAILURE;
    if (cache.find("missing") || cache.hits() != 1U || cache.misses() != 1U)
        return EXIT_FAILURE;
    cache.clear();
    if (!cache.empty() || cache.used_bytes() != 0U ||
        cache.available_bytes() != cache.max_bytes())
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
