#pragma once
#include "wav_decoder.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>
namespace mtb::audio {
bool decode_flac(const std::vector<std::uint8_t>& bytes,DecodedWav& destination,
                 std::size_t max_samples=64u*1024u*1024u);
bool decode_ogg_vorbis(const std::vector<std::uint8_t>& bytes,DecodedWav& destination,
                       std::size_t max_samples=64u*1024u*1024u);
}
