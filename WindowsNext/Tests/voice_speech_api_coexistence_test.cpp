// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
// The app's speech service and the asynchronous voice pipeline both define
// SpeechRequest and SpeechProviderKind. Before the pipeline moved to
// mtb::audio::voice_pipeline, including both headers in one file did not
// compile. This test is that file.
#include "../Source/Core/speech_generation_service.hpp"
#include "../Source/Core/voice_generation_cache.hpp"
#include "../Source/Core/voice_generation_queue.hpp"

#include <cstdio>
#include <type_traits>

int main() {
    static_assert(!std::is_same_v<mtb::audio::SpeechRequest, mtb::audio::voice_pipeline::SpeechRequest>);
    static_assert(!std::is_same_v<mtb::audio::SpeechProviderKind, mtb::audio::voice_pipeline::SpeechProviderKind>);
    mtb::audio::SpeechRequest app;
    app.text = "app";
    mtb::audio::voice_pipeline::SpeechRequest pipeline;
    pipeline.text = "pipeline";
    const bool ok = app.locale == "en" && pipeline.language == "en" &&
                    mtb::audio::voice_pipeline::speech_provider_kind_name(mtb::audio::voice_pipeline::SpeechProviderKind::LocalNPU) !=
                        mtb::audio::voice_pipeline::speech_provider_kind_name(mtb::audio::voice_pipeline::SpeechProviderKind::Online);
    if (!ok) { std::printf("FAILED: voice API coexistence\n"); return 1; }
    std::printf("voice_speech_api_coexistence_test passed\n");
    return 0;
}
