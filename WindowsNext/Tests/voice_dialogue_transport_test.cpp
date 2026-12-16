#include "../Source/Core/voice_dialogue_transport.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>

using namespace mtb::audio;
using enum VoiceDialogueTransportResult;

namespace {
class Sink final : public VoiceDialogueTransportSink {
public:
    struct Event { std::uint64_t id; std::size_t frame; bool start; };
    std::array<Event, 128U> events{};
    std::size_t count = 0U;
    std::uint64_t refuse = 0U;
    bool start(std::uint64_t id, const std::shared_ptr<const VoiceAudioBuffer>& pcm,
               std::size_t frame) noexcept override
    {
        if (id == refuse || !pcm || frame >= (pcm->samples.size() / pcm->channels) ||
            count >= events.size()) return false;
        events[count++] = {id, frame, true};
        return true;
    }
    void stop(std::uint64_t id) noexcept override
    {
        if (count < events.size()) events[count++] = {id, 0U, false};
    }
    bool saw(std::size_t i, std::uint64_t id, std::size_t frame, bool start) const {
        return i < count && events[i].id == id && events[i].frame == frame &&
            events[i].start == start;
    }
};
}

int main() {
    auto pcm = std::make_shared<VoiceAudioBuffer>();
    pcm->sample_rate = 8000U;
    pcm->samples.assign(8000U, 0.25f);
    const std::weak_ptr<const VoiceAudioBuffer> lifetime = pcm;
    VoiceDialogueSequence sequence;
    if (sequence.add({2U, "B", "overlap", 0.5, 1.0, pcm}) != DialogueError::None ||
        sequence.add({1U, "A", "first", 0.0, 1.0, pcm}) != DialogueError::None ||
        sequence.add({3U, "C", "subtitle", 0.0, 2.0, nullptr}) != DialogueError::None ||
        sequence.add({4U, "D", "later", 1.5, 1.0, pcm}) != DialogueError::None) return 1;
    Sink sink;
    {
        VoiceDialogueTransport playback(sink);
        if (playback.replace(sequence) != DialogueError::None) return 2;
        sequence.clear();
        pcm.reset();
        if (lifetime.expired()) return 3;
        if (playback.update(0.0, 1U, true) != Complete || !sink.saw(0U,1U,0U,true))
            return 4;
        if (playback.update(0.25, 1U, true) != Complete || sink.count != 1U) return 5;
        sink.refuse = 2U;
        if (playback.update(0.5, 1U, true) != SinkBusy || sink.count != 1U) return 6;
        sink.refuse = 0U;
        if (playback.update(0.75, 1U, true) != Complete || !sink.saw(1U,2U,2000U,true))
            return 7;
        if (playback.update(1.0, 1U, true) != Complete || !sink.saw(2U,1U,0U,false))
            return 8;
        if (playback.update(1.0, 1U, false) != Complete || !sink.saw(3U,2U,0U,false))
            return 9;
        if (playback.update(1.125, 1U, true) != Complete || !sink.saw(4U,2U,5000U,true))
            return 10;
        if (playback.update(0.25, 1U, true) != Complete || !sink.saw(5U,2U,0U,false) ||
            !sink.saw(6U,1U,2000U,true)) return 11;
        // Forward seek inside the same line stops and repositions it.
        if (playback.update(0.375, 2U, true) != Complete || !sink.saw(7U,1U,0U,false) ||
            !sink.saw(8U,1U,3000U,true)) return 12;
        if (playback.update(1.5, 2U, true) != Complete || !sink.saw(9U,1U,0U,false) ||
            !sink.saw(10U,4U,0U,true)) return 13;
        if (playback.update(std::numeric_limits<double>::quiet_NaN(), 2U, true) != InvalidTime ||
            playback.update(-1.0, 2U, true) != InvalidTime || sink.count != 11U) return 14;
        VoiceDialogueSequence replacement;
        if (playback.replace(replacement) != DialogueError::None ||
            !sink.saw(11U,4U,0U,false) || !lifetime.expired()) return 15;
        if (playback.update(1.5, 2U, true) != Complete || sink.count != 12U) return 16;

        auto another = std::make_shared<VoiceAudioBuffer>();
        another->sample_rate = 8000U;
        another->samples.assign(8000U, 0.1f);
        if (replacement.add({1U,"X","new",1.0,1.0,another}) != DialogueError::None ||
            playback.replace(replacement) != DialogueError::None ||
            playback.update(1.0, 2U, true) != Complete || !sink.saw(12U,1U,0U,true)) return 17;
    }
    if (!sink.saw(13U,1U,0U,false) || sink.count != 14U) return 18;
    return 0;
}
