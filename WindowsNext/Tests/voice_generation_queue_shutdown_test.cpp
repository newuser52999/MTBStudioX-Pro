#include "../Source/Core/voice_generation_queue.hpp"

#include <atomic>
#include <barrier>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <latch>
#include <thread>

namespace {
using namespace mtb::audio;
using namespace mtb::audio::voice_pipeline;

struct BlockingProvider {
    std::latch started{1};
    std::latch cancelled{1};
    std::latch release{1};
    std::function<void()> on_cancel;

    SpeechCapabilities capabilities() const noexcept {
        SpeechCapabilities caps;
        caps.kind = SpeechProviderKind::LocalCPU;
        caps.available = true;
        caps.supports_cancellation = true;
        caps.sample_rate = 24'000U;
        return caps;
    }

    SpeechResult generate(const SpeechRequest&, SpeechGenerationControl& control) {
        started.count_down();
        while (!control.cancelled()) std::this_thread::yield();
        cancelled.count_down();
        release.wait();
        if (on_cancel) on_cancel();
        return {SpeechError::Cancelled, nullptr};
    }
};

bool run_case(bool worker_requests_shutdown) {
    BlockingProvider provider;
    VoiceGenerationQueue<BlockingProvider> queue(provider);
    if (worker_requests_shutdown) {
        provider.on_cancel = [&queue] { queue.shutdown(); };
    }

    SpeechRequest request;
    request.text = "Queue shutdown test";
    request.voice_id = "local-test";
    request.language = "en";
    const auto running = queue.submit(request);
    if (!running) return false;
    provider.started.wait();
    const auto pending = queue.submit(request);
    if (!pending) {
        provider.release.count_down();
        return false;
    }

    std::barrier callers(3);
    std::atomic<int> returned{0};
    auto stop = [&] {
        callers.arrive_and_wait();
        queue.shutdown();
        returned.fetch_add(1, std::memory_order_relaxed);
    };
    std::thread first(stop), second(stop);
    callers.arrive_and_wait();
    provider.cancelled.wait();
    std::cerr << "shutdown requested; worker cancellation observed\n";
    // Keep the worker alive while concurrent callers reach their join path.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    provider.release.count_down();
    std::cerr << "worker released; waiting for concurrent shutdown callers\n";
    first.join();
    second.join();
    if (returned.load(std::memory_order_relaxed) != 2) return false;

    const auto a = queue.wait_for(running, std::chrono::seconds(1));
    const auto b = queue.wait_for(pending, std::chrono::seconds(1));
    queue.shutdown(); // idempotent after both callers return.
    return a && b && a->state == VoiceJobState::Cancelled &&
           b->state == VoiceJobState::Cancelled && !queue.busy() &&
           queue.submit(request) == 0U;
}
} // namespace

int main() {
    return run_case(false) && run_case(true) ? EXIT_SUCCESS : EXIT_FAILURE;
}
