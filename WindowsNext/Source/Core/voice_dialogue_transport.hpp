#pragma once

#include "voice_dialogue_sequence.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace mtb::audio {

// One sink per dialogue transport. start() must not leave a voice behind
// when it returns false. stop() must cease use of the caller's PCM (or keep
// its own shared ownership). All calls are serialized on the mixer owner.
class VoiceDialogueTransportSink {
public:
    virtual ~VoiceDialogueTransportSink() = default;
    virtual bool start(std::uint64_t line_id,
                       const std::shared_ptr<const VoiceAudioBuffer>& audio,
                       std::size_t first_frame) noexcept = 0;
    virtual void stop(std::uint64_t line_id) noexcept = 0;
};

enum class VoiceDialogueTransportResult : std::uint8_t {
    Complete, InvalidTime, SinkBusy
};

// Control-thread scheduler. It snapshots immutable PCM and timing once on
// project/revision replacement, so regular ticks do not rescan PCM or allocate.
// The host must change seek_revision on forward seeks and explicitly replace
// the sequence after editing/reopening. Backward time is also detected.
// Timing resolution is the owner's update cadence, not sample-accurate mixing.
class VoiceDialogueTransport final {
public:
    explicit VoiceDialogueTransport(VoiceDialogueTransportSink& sink) noexcept
        : sink_(sink) {}
    ~VoiceDialogueTransport() { stop_all(); }
    VoiceDialogueTransport(const VoiceDialogueTransport&) = delete;
    VoiceDialogueTransport& operator=(const VoiceDialogueTransport&) = delete;

    [[nodiscard]] DialogueError replace(const VoiceDialogueSequence& sequence)
    {
        try {
            std::vector<Entry> candidate;
            candidate.reserve(sequence.size());
            for (const auto& line : sequence.lines()) {
                if (!line.audio) continue; // Subtitle-only lines are not audio.
                const auto error = VoiceDialogueSequence::validate(line);
                if (error != DialogueError::None) return error;
                candidate.push_back({line.id, line.start_seconds, line.end_seconds(),
                                     line.audio, false});
            }
            stop_all();
            entries_.swap(candidate);
            return DialogueError::None;
        } catch (const std::bad_alloc&) {
            return DialogueError::AllocationFailed;
        }
    }

    [[nodiscard]] VoiceDialogueTransportResult update(
        double seconds, std::uint64_t seek_revision, bool playing) noexcept
    {
        using enum VoiceDialogueTransportResult;
        if (!std::isfinite(seconds) || seconds < 0.0 ||
            seconds > VoiceDialogueSequence::max_timeline_seconds) return InvalidTime;
        if (!playing || (has_position_ &&
            (seek_revision != revision_ || seconds < position_))) stop_all();
        has_position_ = true;
        position_ = seconds;
        revision_ = seek_revision;
        if (!playing) return Complete;

        // Free expired voices before starting new ones at a shared boundary.
        for (auto& entry : entries_) {
            if (entry.started && !active(entry, seconds)) {
                sink_.stop(entry.id);
                entry.started = false;
            }
        }
        auto result = Complete;
        for (auto& entry : entries_) {
            if (entry.start > seconds) break;
            if (entry.started || !active(entry, seconds)) continue;
            // Seeking within a line begins at the corresponding whole sample
            // frame. Clamp only the final floating point rounding case.
            const auto offset = static_cast<std::size_t>(
                (seconds - entry.start) * static_cast<double>(entry.audio->sample_rate));
            const auto frame = (std::min)(offset, (entry.audio->samples.size() / entry.audio->channels) - 1U);
            if (!sink_.start(entry.id, entry.audio, frame)) {
                result = SinkBusy; // Retry, at current offset, on next tick.
                continue;
            }
            entry.started = true;
        }
        return result;
    }

    void stop_all() noexcept
    {
        for (auto& entry : entries_) {
            if (entry.started) sink_.stop(entry.id);
            entry.started = false;
        }
        has_position_ = false;
    }

private:
    struct Entry {
        std::uint64_t id;
        double start;
        double end;
        std::shared_ptr<const VoiceAudioBuffer> audio;
        bool started;
    };
    static bool active(const Entry& entry, double seconds) noexcept
    {
        return seconds >= entry.start && seconds < entry.end;
    }

    VoiceDialogueTransportSink& sink_; // Must outlive the transport.
    std::vector<Entry> entries_;
    double position_ = 0.0;
    std::uint64_t revision_ = 0U;
    bool has_position_ = false;
};

} // namespace mtb::audio
