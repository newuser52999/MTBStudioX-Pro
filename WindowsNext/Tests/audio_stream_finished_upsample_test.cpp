#include "../Source/Core/audio_mixer.hpp"

#include <array>

int main()
{
    using namespace mtb::audio;

    // A one-frame finished stream must remain alive long enough to repeat
    // that sample when the output sample rate is twice the source rate.
    AudioStreamBuffer stream(2U, 1U);
    const std::array<float, 1U> input{{0.625f}};
    if (!stream.valid() || stream.push(input.data(), input.size()) != 1U)
        return 1;
    stream.finish();

    AudioMixer mixer;
    const auto voice = mixer.play_stream(stream, 24000U, AudioBus::Voice);
    if (!voice.valid() || mixer.active_voices() != 1U)
        return 2;

    std::array<float, 1U> first{};
    if (!mixer.mix(first.data(), 1U, 48000U, 1U))
        return 3;
    if (first[0] < 0.624f || first[0] > 0.626f)
        return 4;
    if (mixer.active_voices() != 1U)
        return 5;

    std::array<float, 1U> second{};
    if (!mixer.mix(second.data(), 1U, 48000U, 1U))
        return 6;
    if (second[0] < 0.624f || second[0] > 0.626f)
        return 7;
    if (mixer.active_voices() != 0U)
        return 8;

    return 0;
}
