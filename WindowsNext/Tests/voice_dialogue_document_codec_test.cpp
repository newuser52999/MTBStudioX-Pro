#include "../Source/Core/voice_dialogue_document_codec.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>

using namespace mtb::audio;
using Codec = VoiceDialogueDocumentCodec;
using enum VoiceDialogueCodecError;

namespace {
void set_u32(Codec::Bytes& bytes, std::size_t at, std::uint32_t value) {
    for (std::size_t i = 0U; i < 4U; ++i) {
        bytes[at + i] = static_cast<std::uint8_t>(value & 0xffU);
        value >>= 8U;
    }
}

void renew_checksum(Codec::Bytes& bytes) {
    // Independent wire-format fixture writer for structural rejection tests.
    std::uint32_t hash = 2166136261U;
    for (std::size_t i = 0U; i < bytes.size() - 4U; ++i)
        hash = (hash ^ bytes[i]) * 16777619U;
    set_u32(bytes, bytes.size() - 4U, hash);
}
}

int main() {
    const VoiceDialogueDocument document{
        {0x0102030405060708ULL, 7U, "NPC", "First\nline", 0.25, 10.0},
        {2U, 0U, "Narrator", "Subtitle", 1.0, 0.5},
        {3U, 7U, "NPC", "Final", 86399.5, 100.0}
    };
    Codec::Bytes encoded;
    if (Codec::encode(document, encoded) != None) return 1;
    const std::array<std::uint8_t, 20U> prefix{
        'M','T','V','D',1U,0U,0U,0U,3U,0U,0U,0U,8U,7U,6U,5U,4U,3U,2U,1U
    };
    if (!std::equal(prefix.begin(), prefix.end(), encoded.begin())) return 2;
    VoiceDialogueDocument output;
    if (Codec::decode(encoded, output) != None || output != document) return 3;

    // Every shorter input and every single-bit corruption is rejected.
    for (std::size_t n = 0U; n < encoded.size(); ++n) {
        if (Codec::decode(std::span<const std::uint8_t>(encoded).first(n), output) == None ||
            output != document) return 4;
    }
    for (std::size_t n = 0U; n < encoded.size(); ++n) {
        for (unsigned bit = 0U; bit < 8U; ++bit) {
            auto corrupt = encoded;
            corrupt[n] ^= static_cast<std::uint8_t>(1U << bit);
            if (Codec::decode(corrupt, output) == None || output != document) return 5;
        }
    }

    // Valid checksum but invalid payload structures must still be rejected.
    auto malformed = encoded;
    set_u32(malformed, 8U, 4097U);
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != CapacityExceeded || output != document) return 6;
    malformed = encoded;
    set_u32(malformed, 44U, 257U);
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != CapacityExceeded || output != document) return 7;
    malformed = encoded;
    set_u32(malformed, 48U, 16384U);
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != Truncated || output != document) return 8;
    malformed = encoded;
    malformed[52U] = 0U; // Invalid speaker control.
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != InvalidRecord || output != document) return 9;
    malformed = encoded;
    malformed.insert(malformed.end() - 4, 0U);
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != TrailingBytes || output != document) return 10;
    malformed = encoded;
    const auto second = Codec::header_bytes + Codec::record_bytes +
        document[0].speaker_id.size() + document[0].text.size();
    std::copy_n(malformed.begin() + 12, 8, malformed.begin() + static_cast<std::ptrdiff_t>(second));
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != DuplicateLine || output != document) return 11;
    malformed = encoded;
    set_u32(malformed, 4U, 2U);
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != UnsupportedVersion || output != document) return 12;
    malformed = encoded;
    const auto nan = std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN());
    set_u32(malformed, 28U, static_cast<std::uint32_t>(nan));
    set_u32(malformed, 32U, static_cast<std::uint32_t>(nan >> 32U));
    renew_checksum(malformed);
    if (Codec::decode(malformed, output) != InvalidRecord || output != document) return 13;

    auto invalid = document;
    auto previous = encoded;
    invalid[0].text = std::string("a\0b", 3U);
    if (Codec::encode(invalid, encoded) != InvalidRecord || encoded != previous) return 14;
    invalid = document;
    invalid[0].line_id = invalid[1].line_id;
    if (Codec::encode(invalid, encoded) != DuplicateLine || encoded != previous) return 15;
    invalid = document;
    invalid[2].asset_id = 0U; // Unbound fallback extends past timeline.
    if (Codec::encode(invalid, encoded) != InvalidRecord || encoded != previous) return 16;

    // Bound line's actual PCM duration, not unused fallback, controls restore.
    auto pcm = std::make_shared<VoiceAudioBuffer>();
    pcm->sample_rate = 8000U;
    pcm->samples.assign(4000U, 0.25f);
    VoiceAssetRegistry assets;
    if (assets.register_with_id(7U, pcm) != VoiceAssetError::None) return 17;
    VoiceDialogueSequence sequence;
    if (restore_voice_dialogue_document(output, assets, sequence) !=
            VoiceDialogueDocumentError::None || sequence.duration_seconds() != 86400.0 ||
        sequence.find(3U)->audio != pcm) return 18;

    VoiceDialogueDocument maximum;
    for (std::size_t n = 1U; n <= VoiceDialogueSequence::max_lines; ++n)
        maximum.push_back({n, 0U, "A", "B", 0.0, 1.0});
    maximum[0].speaker_id.assign(VoiceDialogueSequence::max_speaker_bytes, 's');
    maximum[0].text.assign(VoiceDialogueSequence::max_text_bytes, 't');
    maximum[1].text = "\xc3\xa9\xe2\x98\x83"; // Preserve UTF-8 bytes verbatim.
    if (Codec::encode(maximum, encoded) != None || Codec::decode(encoded, output) != None ||
        output != maximum) return 19;
    const auto large = encoded;
    maximum.push_back(maximum.back());
    if (Codec::encode(maximum, encoded) != CapacityExceeded || encoded != large) return 20;
    if (Codec::encode({}, encoded) != None || encoded.size() != 16U ||
        Codec::decode(encoded, output) != None || !output.empty()) return 21;
    return 0;
}
