#include "../Source/Core/voice_speech_provider.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;

struct MockProvider {
    SpeechProviderKind kind = SpeechProviderKind::LocalCPU;
    unsigned calls = 0U;

    SpeechCapabilities capabilities() const noexcept {
        SpeechCapabilities caps;
        caps.kind = kind;
        caps.available = true;
        caps.sample_rate = 24'000U;
        return caps;
    }

    SpeechResult generate(const SpeechRequest&, SpeechGenerationControl&) {
        ++calls;
        auto audio = std::make_shared<VoiceAudioBuffer>();
        audio->sample_rate = 24'000U;
        audio->channels = 1U;
        audio->samples = {0.0f};
        return {SpeechError::None, std::move(audio)};
    }
};
} // namespace

int main() {
    using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;
    MockProvider provider;
    VoiceSpeechService<MockProvider> service(provider);
    SpeechRequest request;
    request.text = "local first";
    request.voice_id = "test";

    provider.kind = static_cast<SpeechProviderKind>(255U);
    SpeechGenerationControl control;
    const auto invalid = service.generate(request, control);
    if (service.available() || service.local() ||
        invalid.error != SpeechError::ProviderUnavailable ||
        provider.calls != 0U) {
        std::cerr << "unknown provider kind accepted as local\n";
        return EXIT_FAILURE;
    }

    provider.kind = SpeechProviderKind::Online;
    if (!service.available() || service.local() ||
        service.generate(request, control).error != SpeechError::OnlineNotApproved ||
        provider.calls != 0U) return EXIT_FAILURE;
    request.allow_online = true; // mock only; no network.
    if (!service.generate(request, control) || provider.calls != 1U)
        return EXIT_FAILURE;

    request.allow_online = false;
    provider.kind = SpeechProviderKind::LocalNPU;
    if (!service.available() || !service.local() ||
        !service.generate(request, control) || provider.calls != 2U)
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
