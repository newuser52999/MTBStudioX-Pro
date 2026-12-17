#pragma once

#include "voice_dialogue_document.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::audio {

enum class VoiceDialogueCodecError : std::uint8_t {
    None, InvalidHeader, UnsupportedVersion, CapacityExceeded,
    Truncated, TrailingBytes, InvalidChecksum, InvalidRecord,
    DuplicateLine, AllocationFailed
};

// Version 1: "MTVD", little-endian u32 version, u32 line count,
// repeated [u64 line ID, u64 asset ID, binary64 start, binary64 fallback,
// u32 speaker byte count, u32 text byte count, speaker bytes, text bytes],
// and a little-endian FNV-1a u32 checksum over all preceding bytes.
// The checksum detects accidental damage, not malicious modification.
// Audio remains in the separate asset store. Restore against the registry
// is still required to check attached PCM and actual timeline duration.
class VoiceDialogueDocumentCodec final {
public:
    using Bytes = std::vector<std::uint8_t>;
    static constexpr std::size_t header_bytes = 12U;
    static constexpr std::size_t record_bytes = 40U;
    static constexpr std::size_t checksum_bytes = 4U;
    static constexpr std::size_t max_encoded_bytes =
        header_bytes + checksum_bytes + VoiceDialogueSequence::max_lines *
        (record_bytes + VoiceDialogueSequence::max_speaker_bytes +
         VoiceDialogueSequence::max_text_bytes);

    [[nodiscard]] static VoiceDialogueCodecError encode(
        const VoiceDialogueDocument& document, Bytes& output)
    {
        using enum VoiceDialogueCodecError;
        if (document.size() > VoiceDialogueSequence::max_lines)
            return CapacityExceeded;
        try {
            std::unordered_set<std::uint64_t> ids;
            ids.reserve(document.size());
            std::size_t size = header_bytes + checksum_bytes;
            for (const auto& record : document) {
                if (!valid_record(record)) return InvalidRecord;
                if (!ids.insert(record.line_id).second) return DuplicateLine;
                size += record_bytes + record.speaker_id.size() + record.text.size();
            }
            Bytes candidate;
            candidate.reserve(size);
            candidate.insert(candidate.end(), {'M', 'T', 'V', 'D'});
            append_le(candidate, 1U, 4U);
            append_le(candidate, document.size(), 4U);
            for (const auto& record : document) {
                append_le(candidate, record.line_id, 8U);
                append_le(candidate, record.asset_id, 8U);
                append_le(candidate, std::bit_cast<std::uint64_t>(record.start_seconds), 8U);
                append_le(candidate, std::bit_cast<std::uint64_t>(record.fallback_duration), 8U);
                append_le(candidate, record.speaker_id.size(), 4U);
                append_le(candidate, record.text.size(), 4U);
                append_string(candidate, record.speaker_id);
                append_string(candidate, record.text);
            }
            append_le(candidate, checksum(candidate), checksum_bytes);
            output.swap(candidate);
            return None;
        } catch (const std::bad_alloc&) {
            return AllocationFailed;
        }
    }

    [[nodiscard]] static VoiceDialogueCodecError decode(
        std::span<const std::uint8_t> input, VoiceDialogueDocument& output)
    {
        using enum VoiceDialogueCodecError;
        if (input.size() > max_encoded_bytes) return CapacityExceeded;
        if (input.size() < header_bytes + checksum_bytes) return Truncated;
        if (input[0] != 'M' || input[1] != 'T' || input[2] != 'V' || input[3] != 'D')
            return InvalidHeader;
        if (read_le(input.subspan(4U, 4U)) != 1U) return UnsupportedVersion;
        const auto count = static_cast<std::size_t>(read_le(input.subspan(8U, 4U)));
        if (count > VoiceDialogueSequence::max_lines) return CapacityExceeded;
        const auto payload = input.first(input.size() - checksum_bytes);
        if (checksum(payload) != read_le(input.last(checksum_bytes)))
            return InvalidChecksum;
        auto remaining = payload.subspan(header_bytes);
        if (count > remaining.size() / record_bytes) return Truncated;
        try {
            VoiceDialogueDocument candidate;
            candidate.reserve(count);
            std::unordered_set<std::uint64_t> ids;
            ids.reserve(count);
            for (std::size_t i = 0U; i < count; ++i) {
                if (remaining.size() < record_bytes) return Truncated;
                VoiceDialogueRecord record;
                record.line_id = read_le(remaining.first(8U));
                record.asset_id = read_le(remaining.subspan(8U, 8U));
                record.start_seconds = std::bit_cast<double>(read_le(remaining.subspan(16U, 8U)));
                record.fallback_duration = std::bit_cast<double>(read_le(remaining.subspan(24U, 8U)));
                const auto speaker_size = static_cast<std::size_t>(read_le(remaining.subspan(32U, 4U)));
                const auto text_size = static_cast<std::size_t>(read_le(remaining.subspan(36U, 4U)));
                remaining = remaining.subspan(record_bytes);
                if (speaker_size > VoiceDialogueSequence::max_speaker_bytes ||
                    text_size > VoiceDialogueSequence::max_text_bytes)
                    return CapacityExceeded;
                if (speaker_size > remaining.size() ||
                    text_size > remaining.size() - speaker_size) return Truncated;
                record.speaker_id.assign(reinterpret_cast<const char*>(remaining.data()), speaker_size);
                remaining = remaining.subspan(speaker_size);
                record.text.assign(reinterpret_cast<const char*>(remaining.data()), text_size);
                remaining = remaining.subspan(text_size);
                if (!valid_record(record)) return InvalidRecord;
                if (!ids.insert(record.line_id).second) return DuplicateLine;
                candidate.push_back(std::move(record));
            }
            if (!remaining.empty()) return TrailingBytes;
            output.swap(candidate);
            return None;
        } catch (const std::bad_alloc&) {
            return AllocationFailed;
        }
    }

private:
    static_assert(sizeof(double) == sizeof(std::uint64_t) &&
                  std::numeric_limits<double>::is_iec559);

    [[nodiscard]] static bool valid_record(const VoiceDialogueRecord& record) noexcept
    {
        using Sequence = VoiceDialogueSequence;
        if (record.line_id == 0U || record.speaker_id.empty() ||
            record.speaker_id.size() > Sequence::max_speaker_bytes ||
            record.text.empty() || record.text.size() > Sequence::max_text_bytes ||
            record.text.find('\0') != std::string::npos ||
            !std::isfinite(record.start_seconds) || record.start_seconds < 0.0 ||
            record.start_seconds >= Sequence::max_timeline_seconds ||
            !std::isfinite(record.fallback_duration) || record.fallback_duration <= 0.0)
            return false;
        if (std::ranges::any_of(record.speaker_id, [](char ch) {
            const auto byte = static_cast<unsigned char>(ch);
            return byte < 0x20U || byte == 0x7fU;
        })) return false;
        // A bound line uses the actual PCM duration instead of its fallback.
        // Do not reject a valid attached line whose unused fallback is longer.
        if (record.asset_id == 0U) {
            const auto end = record.start_seconds + record.fallback_duration;
            if (!std::isfinite(end) || end <= record.start_seconds ||
                end > Sequence::max_timeline_seconds) return false;
        }
        return true;
    }

    static void append_le(Bytes& output, std::uint64_t value, std::size_t bytes)
    {
        for (std::size_t i = 0U; i < bytes; ++i) {
            output.push_back(static_cast<std::uint8_t>(value & 0xffU));
            value >>= 8U;
        }
    }

    [[nodiscard]] static std::uint64_t read_le(std::span<const std::uint8_t> bytes) noexcept
    {
        std::uint64_t result = 0U;
        for (std::size_t i = 0U; i < bytes.size(); ++i)
            result |= static_cast<std::uint64_t>(bytes[i]) << (i * 8U);
        return result;
    }

    static void append_string(Bytes& output, std::string_view value)
    {
        for (const char ch : value)
            output.push_back(static_cast<std::uint8_t>(ch));
    }

    [[nodiscard]] static std::uint32_t checksum(std::span<const std::uint8_t> bytes) noexcept
    {
        std::uint32_t result = 2166136261U;
        for (const auto byte : bytes) {
            result ^= byte;
            result *= 16777619U;
        }
        return result;
    }
};

} // namespace mtb::audio
