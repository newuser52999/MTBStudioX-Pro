#include "../Source/Core/kokoro_provider_contract.hpp"
using namespace mtb::audio::kokoro;
int main() {
    KokoroSynthesisRequest request;
    request.text = "Hello from MTBStudioX Pro";
    request.language = "a";
    request.voice = "af_heart";
    request.relative_output_path = "Audio/Dialogue/hello.wav";
    if (KokoroProviderContract::validate(request) != KokoroRequestError::None) return 1;
    request.speed = 3.0F;
    if (KokoroProviderContract::validate(request) != KokoroRequestError::InvalidSpeed) return 2;
    request.speed = 1.0F;
    request.relative_output_path = "../outside.wav";
    if (KokoroProviderContract::validate(request) != KokoroRequestError::InvalidOutputPath) return 3;
    request.relative_output_path = "Audio/hello.wav";
    request.voice = "voice;execute";
    if (KokoroProviderContract::validate(request) != KokoroRequestError::InvalidVoice) return 4;
    if (!KokoroProviderContract::validate_output({24000U,1U,16U,128U})) return 5;
    if (KokoroProviderContract::validate_output({44100U,2U,16U,128U})) return 6;
    if (KokoroProviderContract::enabled_by_default) return 7;
    return 0;
}