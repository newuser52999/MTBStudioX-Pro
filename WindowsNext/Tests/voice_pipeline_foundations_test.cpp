#include "../Source/Core/voice_audio_storage.hpp"
#include "../Source/Core/voice_generation_cache.hpp"
#include "../Source/Core/voice_generation_queue.hpp"

#include <chrono>
#include <memory>
#include <sstream>
#include <string>

namespace {

using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;

struct LocalTestProvider {
    [[nodiscard]] SpeechCapabilities capabilities() const noexcept
    {
        SpeechCapabilities result;
        result.kind = SpeechProviderKind::LocalCPU;
        result.available = true;
        result.supports_pitch = true;
        result.supports_speed = true;
        result.supports_volume = true;
        result.supports_cancellation = true;
        result.supports_progress = true;
        result.supports_multilingual = true;
        result.sample_rate = 24'000U;
        return result;
    }

    [[nodiscard]] SpeechResult generate(
        const SpeechRequest&,
        SpeechGenerationControl& control)
    {
        if (control.cancelled()) {
            return {SpeechError::Cancelled, nullptr};
        }

        auto audio = std::make_shared<VoiceAudioBuffer>();
        audio->sample_rate = 24'000U;
        audio->channels = 1U;
        audio->samples = {0.0f, 0.25f, -0.25f, 0.0f};
        control.set_progress(1.0f);
        return {SpeechError::None, std::move(audio)};
    }
};

struct OnlineTestProvider : LocalTestProvider {
    [[nodiscard]] SpeechCapabilities capabilities() const noexcept
    {
        auto result = LocalTestProvider::capabilities();
        result.kind = SpeechProviderKind::Online;
        return result;
    }
};

} // namespace

int main()
{
    using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;

    auto audio = std::make_shared<VoiceAudioBuffer>();
    audio->sample_rate = 48'000U;
    audio->channels = 2U;
    audio->samples = {0.0f, 0.0f, 0.5f, -0.5f};
    if (!audio->valid() || audio->frame_count() != 2U ||
        audio->byte_size() != 4U * sizeof(float) ||
        audio->duration_seconds() <= 0.0) return 1;

    VoiceDialogueSequence sequence;
    DialogueLine line;
    line.id = 7U;
    line.speaker_id = "npc";
    line.text = "Hello";
    line.start_seconds = 0.0;
    line.fallback_duration = 1.0;
    if (sequence.add(std::move(line)) != DialogueError::None) return 2;

    VoiceAssetRegistry assets;
    const auto registered = assets.register_audio(audio);
    if (!registered || registered.id == 0U ||
        assets.size() != 1U ||
        assets.used_bytes() != audio->byte_size()) return 3;
    if (assets.register_with_id(registered.id, audio) !=
        VoiceAssetError::DuplicateId) return 4;
    if (assets.attach_to_dialogue(registered.id, sequence, 7U) !=
        VoiceAssetError::None) return 5;
    const auto* attached = sequence.find(7U);
    if (!attached || attached->audio != audio) return 6;

    SpeechRequest request;
    request.text = "Hello";
    request.voice_id = "local-test";
    request.language = "en";
    const auto key = VoiceGenerationCache::make_key(request, "local-test-provider");
    VoiceGenerationCache cache(4U, 4096U);
    if (cache.insert(key, audio) != VoiceCacheError::None ||
        !cache.contains(key) || cache.peek(key) != audio ||
        cache.used_bytes() != audio->byte_size()) return 7;
    if (cache.find(key) != audio || cache.hits() != 1U) return 8;

    std::stringstream wav(std::ios::in | std::ios::out | std::ios::binary);
    if (VoiceWavStorage::write(wav, *audio) != VoiceStorageError::None)
        return 9;
    wav.seekg(0);
    const auto restored = VoiceWavStorage::read(wav);
    if (!restored || restored.audio->sample_rate != audio->sample_rate ||
        restored.audio->channels != audio->channels ||
        restored.audio->samples.size() != audio->samples.size()) return 10;

    LocalTestProvider provider;
    VoiceSpeechService<LocalTestProvider> service(provider);
    SpeechGenerationControl control;
    const auto generated = service.generate(request, control);
    if (!generated || generated.audio->sample_rate != 24'000U ||
        control.progress() != 1.0f) return 11;

    OnlineTestProvider online_provider;
    VoiceSpeechService<OnlineTestProvider> online_service(online_provider);
    SpeechGenerationControl online_control;
    if (online_service.generate(request, online_control).error !=
        SpeechError::OnlineNotApproved) return 12;

    VoiceGenerationQueue<LocalTestProvider> queue(provider);
    const auto job = queue.submit(request);
    if (job == 0U) return 13;
    const auto completed = queue.wait_for(job, std::chrono::seconds(2));
    if (!completed || completed->state != VoiceJobState::Completed ||
        completed->error != SpeechError::None) return 14;
    const auto result = queue.take_result(job);
    if (!result || !static_cast<bool>(*result)) return 15;
    queue.shutdown();

    if (assets.remove(registered.id) != true ||
        assets.size() != 0U || assets.used_bytes() != 0U) return 16;
    return 0;
}
