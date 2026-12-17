#pragma once

#include "voice_audio_buffer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::audio {

enum class DialogueError : std::uint8_t {
    None,
    InvalidId,
    InvalidSpeaker,
    InvalidText,
    InvalidTiming,
    InvalidAudio,
    DuplicateId,
    CapacityExceeded,
    AllocationFailed,
    NotFound
};

[[nodiscard]] constexpr std::string_view
dialogue_error_name(DialogueError error) noexcept
{
    using enum DialogueError;

    switch (error) {
        case None:
            return "None";
        case InvalidId:
            return "InvalidId";
        case InvalidSpeaker:
            return "InvalidSpeaker";
        case InvalidText:
            return "InvalidText";
        case InvalidTiming:
            return "InvalidTiming";
        case InvalidAudio:
            return "InvalidAudio";
        case DuplicateId:
            return "DuplicateId";
        case CapacityExceeded:
            return "CapacityExceeded";
        case AllocationFailed:
            return "AllocationFailed";
        case NotFound:
            return "NotFound";
    }

    return "Unknown";
}

struct DialogueLine {
    std::uint64_t id = 0U;

    std::string speaker_id;
    std::string text;

    double start_seconds = 0.0;
    double fallback_duration = 1.0;

    std::shared_ptr<const VoiceAudioBuffer> audio;

    [[nodiscard]] double duration_seconds()
        const noexcept
    {
        return audio
            ? audio->duration_seconds()
            : fallback_duration;
    }

    [[nodiscard]] double end_seconds()
        const noexcept
    {
        return start_seconds + duration_seconds();
    }

    [[nodiscard]] bool active_at(
        double time) const noexcept
    {
        return std::isfinite(time) &&
               time >= start_seconds &&
               time < end_seconds();
    }
};

class VoiceDialogueSequence final {
public:
    static constexpr std::size_t max_lines = 4096U;
    static constexpr std::size_t max_text_bytes =
        16'384U;
    static constexpr std::size_t max_speaker_bytes =
        256U;

    static constexpr double max_timeline_seconds =
        86'400.0;

    [[nodiscard]] static DialogueError validate(
        const DialogueLine& line) noexcept
    {
        using enum DialogueError;

        if (line.id == 0U) {
            return InvalidId;
        }

        if (line.speaker_id.empty() ||
            line.speaker_id.size() > max_speaker_bytes ||
            has_control_characters(line.speaker_id)) {
            return InvalidSpeaker;
        }

        if (line.text.empty() ||
            line.text.size() > max_text_bytes ||
            line.text.find('\0') != std::string::npos) {
            return InvalidText;
        }

        if (!std::isfinite(line.start_seconds) ||
            line.start_seconds < 0.0 ||
            !std::isfinite(line.fallback_duration) ||
            line.fallback_duration <= 0.0) {
            return InvalidTiming;
        }

        if (line.audio && !line.audio->valid()) {
            return InvalidAudio;
        }

        const double end = line.end_seconds();

        if (!std::isfinite(end) ||
            end > max_timeline_seconds ||
            end <= line.start_seconds) {
            return InvalidTiming;
        }

        return None;
    }

    [[nodiscard]] DialogueError reserve(
        std::size_t capacity) noexcept
    {
        if (capacity > max_lines) {
            return DialogueError::CapacityExceeded;
        }

        try {
            lines_.reserve(capacity);
        } catch (const std::bad_alloc&) {
            return DialogueError::AllocationFailed;
        }

        return DialogueError::None;
    }

    [[nodiscard]] DialogueError add(
        DialogueLine line) noexcept
    {
        using enum DialogueError;

        const auto error = validate(line);

        if (error != None) {
            return error;
        }

        if (find(line.id) != nullptr) {
            return DuplicateId;
        }

        if (lines_.size() >= max_lines) {
            return CapacityExceeded;
        }

        const auto position =
            std::ranges::upper_bound(
                lines_,
                line,
                order_before);

        try {
            lines_.insert(position, std::move(line));
        } catch (const std::bad_alloc&) {
            return AllocationFailed;
        }

        return None;
    }

    [[nodiscard]] DialogueError append(
        DialogueLine line,
        double gap_seconds = 0.0) noexcept
    {
        if (!std::isfinite(gap_seconds) ||
            gap_seconds < 0.0) {
            return DialogueError::InvalidTiming;
        }

        line.start_seconds =
            duration_seconds() + gap_seconds;

        return add(std::move(line));
    }

    [[nodiscard]] DialogueError remove(
        std::uint64_t id) noexcept
    {
        const auto it = std::ranges::find(
            lines_,
            id,
            &DialogueLine::id);

        if (it == lines_.end()) {
            return DialogueError::NotFound;
        }

        lines_.erase(it);

        return DialogueError::None;
    }

    [[nodiscard]] DialogueError attach_audio(
        std::uint64_t id,
        std::shared_ptr<const VoiceAudioBuffer> audio)
        noexcept
    {
        if (!audio || !audio->valid()) {
            return DialogueError::InvalidAudio;
        }

        const auto it = std::ranges::find(
            lines_,
            id,
            &DialogueLine::id);

        if (it == lines_.end()) {
            return DialogueError::NotFound;
        }

        const double end =
            it->start_seconds +
            audio->duration_seconds();

        if (!std::isfinite(end) ||
            end > max_timeline_seconds ||
            end <= it->start_seconds) {
            return DialogueError::InvalidTiming;
        }

        it->audio = std::move(audio);

        return DialogueError::None;
    }

    [[nodiscard]] DialogueError detach_audio(
        std::uint64_t id) noexcept
    {
        const auto it = std::ranges::find(
            lines_,
            id,
            &DialogueLine::id);

        if (it == lines_.end()) {
            return DialogueError::NotFound;
        }

        const double end =
            it->start_seconds + it->fallback_duration;

        if (!std::isfinite(end) ||
            end > max_timeline_seconds ||
            end <= it->start_seconds) {
            return DialogueError::InvalidTiming;
        }

        it->audio.reset();

        return DialogueError::None;
    }

    [[nodiscard]] bool contains(
        std::uint64_t id) const noexcept
    {
        return find(id) != nullptr;
    }

    [[nodiscard]] const DialogueLine* find(
        std::uint64_t id) const noexcept
    {
        const auto it = std::ranges::find(
            lines_,
            id,
            &DialogueLine::id);

        return it != lines_.end()
            ? &(*it)
            : nullptr;
    }

    [[nodiscard]] const DialogueLine* active_line(
        double time) const noexcept
    {
        if (!std::isfinite(time) || time < 0.0) {
            return nullptr;
        }

        for (const auto& line : lines_) {
            if (line.start_seconds > time) {
                break;
            }

            if (line.active_at(time)) {
                return &line;
            }
        }

        return nullptr;
    }

    [[nodiscard]] std::vector<std::uint64_t>
    active_line_ids(double time) const
    {
        std::vector<std::uint64_t> result;

        if (!std::isfinite(time) || time < 0.0) {
            return result;
        }

        for (const auto& line : lines_) {
            if (line.start_seconds > time) {
                break;
            }

            if (line.active_at(time)) {
                result.push_back(line.id);
            }
        }

        return result;
    }

    [[nodiscard]] const DialogueLine* next_line(
        double time) const noexcept
    {
        if (!std::isfinite(time) || time < 0.0) {
            return nullptr;
        }

        const auto it = std::ranges::lower_bound(
            lines_,
            time,
            {},
            &DialogueLine::start_seconds);

        return it != lines_.end()
            ? &(*it)
            : nullptr;
    }

    [[nodiscard]] double duration_seconds()
        const noexcept
    {
        double duration = 0.0;

        for (const auto& line : lines_) {
            duration = (std::max)(
                duration,
                line.end_seconds());
        }

        return duration;
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return lines_.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return lines_.empty();
    }

    [[nodiscard]] const std::vector<DialogueLine>&
    lines() const noexcept
    {
        return lines_;
    }

    void clear() noexcept {
        lines_.clear();
    }

private:
    [[nodiscard]] static bool has_control_characters(
        std::string_view value) noexcept
    {
        return std::ranges::any_of(
            value,
            [](char ch) noexcept {
                const auto byte =
                    static_cast<unsigned char>(ch);

                return byte < 0x20U || byte == 0x7FU;
            });
    }

    [[nodiscard]] static constexpr bool order_before(
        const DialogueLine& first,
        const DialogueLine& second) noexcept
    {
        if (first.start_seconds ==
            second.start_seconds) {
            return first.id < second.id;
        }

        return first.start_seconds <
               second.start_seconds;
    }

    std::vector<DialogueLine> lines_;
};

} // namespace mtb::audio