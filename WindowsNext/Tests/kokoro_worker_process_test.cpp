#include "../Source/Core/kokoro_worker_process.hpp"
#include "../Source/Core/kokoro_speech_provider.hpp"
#include <filesystem>
#include <vector>
using namespace mtb::audio;
using namespace mtb::audio::kokoro;
int main() {
    KokoroSynthesisRequest request;
    request.text = "hello";
    request.voice = "af_heart";
    request.relative_output_path = "Audio/hello.wav";
    KokoroWorkerProcess missing({}, {}, 1000U, 1024U);
    if (missing.configured()) return 4;
    const auto invalid = missing.synthesize(request);
#ifdef _WIN32
    if (invalid.error != WorkerProcessError::InvalidConfiguration) return 1;
#else
    if (invalid.error != WorkerProcessError::UnsupportedPlatform) return 1;
    KokoroWorkerProcess unsupported("python", "worker.py");
    if (unsupported.synthesize(request).error != WorkerProcessError::UnsupportedPlatform) return 2;
#endif
    KokoroWorkerProcess valid_config("python.exe", "kokoro_worker.py");
    KokoroSpeechProvider disabled(valid_config);
    if (disabled.available()) return 3;
    return 0;
}