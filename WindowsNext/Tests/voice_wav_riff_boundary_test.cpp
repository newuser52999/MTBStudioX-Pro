#include "../Source/Core/voice_audio_storage.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace {
using namespace mtb::audio;

void write_riff_size(std::string& wav, std::uint32_t size) {
    for (unsigned int i = 0; i < 4U; ++i)
        wav[4U + i] = static_cast<char>((size >> (8U * i)) & 0xffU);
}

VoiceStorageResult decode(const std::string& bytes) {
    std::istringstream in(bytes, std::ios::binary);
    return VoiceWavStorage::read(in);
}
} // namespace

int main() {
    using namespace mtb::audio;
    VoiceAudioBuffer audio;
    audio.sample_rate = 24'000U;
    audio.channels = 1U;
    audio.samples = {0.0f, 0.25f, -0.25f, 0.0f};
    std::ostringstream out(std::ios::binary);
    if (VoiceWavStorage::write(out, audio) != VoiceStorageError::None)
        return EXIT_FAILURE;
    const std::string original = out.str();
    if (!decode(original)) return EXIT_FAILURE;

    // RIFF claims more bytes than exist beyond the complete data chunk.
    std::string truncated = original;
    write_riff_size(truncated, static_cast<std::uint32_t>(original.size() - 8U + 8U));
    if (decode(truncated)) {
        std::cerr << "accepted truncated RIFF after complete PCM data\n";
        return EXIT_FAILURE;
    }

    // A valid trailing unknown chunk (odd size, padded) is legal.
    const std::string metadata("JUNK\x01\0\0\0x\0", 10U);
    std::string tagged = original + metadata;
    write_riff_size(tagged, static_cast<std::uint32_t>(tagged.size() - 8U));
    std::istringstream valid_stream(tagged + "NEXT", std::ios::binary);
    const auto read = VoiceWavStorage::read(valid_stream);
    if (!read || read.audio->samples != audio.samples || valid_stream.peek() != 'N')
        return EXIT_FAILURE;

    // Missing padding, incomplete chunk header, and duplicate PCM are rejected.
    std::string missing_pad = tagged;
    missing_pad.pop_back();
    if (decode(missing_pad)) return EXIT_FAILURE;

    std::string malformed = original + "abc";
    write_riff_size(malformed, static_cast<std::uint32_t>(malformed.size() - 8U));
    if (decode(malformed)) return EXIT_FAILURE;

    std::string duplicate = original + original.substr(36U);
    write_riff_size(duplicate, static_cast<std::uint32_t>(duplicate.size() - 8U));
    if (decode(duplicate)) return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
