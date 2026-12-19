#pragma once

#include "voice_audio_buffer.hpp"
#include "voice_dialogue_sequence.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <unordered_map>
#include <utility>

namespace mtb::audio {

using VoiceAssetId = std::uint64_t;

enum class VoiceAssetError : std::uint8_t {
    None,
    InvalidId,
    InvalidAudio,
    DuplicateId,
    CapacityExceeded,
    AllocationFailed,
    NotFound,
    DialogueNotFound,
    DialogueRejected
};

struct VoiceAssetResult {
    VoiceAssetError error = VoiceAssetError::InvalidAudio;
    VoiceAssetId id = 0U;

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return error == VoiceAssetError::None && id != 0U;
    }
};

// Registry calls are synchronized; generated buffers are immutable once
// published. Project persistence remains the responsibility of the project
// owner, which serializes calls to VoicePersistentAssetStore.
class VoiceAssetRegistry final {
public:
    static constexpr std::size_t max_assets = 4096U;
    static constexpr std::size_t max_bytes = 128U * 1024U * 1024U;

    VoiceAssetRegistry() = default;
    VoiceAssetRegistry(const VoiceAssetRegistry&) = delete;
    VoiceAssetRegistry& operator=(const VoiceAssetRegistry&) = delete;

    [[nodiscard]] VoiceAssetResult register_audio(
        std::shared_ptr<const VoiceAudioBuffer> audio)
    {
        if (!audio || !audio->valid()) {
            return {VoiceAssetError::InvalidAudio, 0U};
        }

        std::lock_guard lock(mutex_);
        if (next_id_ == 0U) {
            return {VoiceAssetError::CapacityExceeded, 0U};
        }

        const VoiceAssetId id = next_id_;
        const auto error = insert_locked(id, std::move(audio));
        if (error != VoiceAssetError::None) {
            return {error, 0U};
        }

        next_id_ = id == (std::numeric_limits<VoiceAssetId>::max)()
            ? 0U
            : id + 1U;
        return {VoiceAssetError::None, id};
    }

    [[nodiscard]] VoiceAssetError register_with_id(
        VoiceAssetId id,
        std::shared_ptr<const VoiceAudioBuffer> audio)
    {
        if (id == 0U) {
            return VoiceAssetError::InvalidId;
        }
        if (!audio || !audio->valid()) {
            return VoiceAssetError::InvalidAudio;
        }

        std::lock_guard lock(mutex_);
        const auto error = insert_locked(id, std::move(audio));
        if (error != VoiceAssetError::None) {
            return error;
        }

        if (next_id_ != 0U && id >= next_id_) {
            next_id_ = id == (std::numeric_limits<VoiceAssetId>::max)()
                ? 0U
                : id + 1U;
        }
        return VoiceAssetError::None;
    }

    [[nodiscard]] VoiceAssetError attach_to_dialogue(
        VoiceAssetId asset_id,
        VoiceDialogueSequence& sequence,
        std::uint64_t dialogue_id) const
    {
        std::shared_ptr<const VoiceAudioBuffer> audio;
        {
            std::lock_guard lock(mutex_);
            const auto it = assets_.find(asset_id);
            if (it == assets_.end()) {
                return VoiceAssetError::NotFound;
            }
            audio = it->second;
        }

        const auto result = sequence.attach_audio(dialogue_id, std::move(audio));
        if (result == DialogueError::None) {
            return VoiceAssetError::None;
        }
        if (result == DialogueError::NotFound) {
            return VoiceAssetError::DialogueNotFound;
        }
        return VoiceAssetError::DialogueRejected;
    }

    [[nodiscard]] std::shared_ptr<const VoiceAudioBuffer> find(
        VoiceAssetId id) const
    {
        std::lock_guard lock(mutex_);
        const auto it = assets_.find(id);
        return it == assets_.end() ? nullptr : it->second;
    }

    [[nodiscard]] bool contains(VoiceAssetId id) const
    {
        std::lock_guard lock(mutex_);
        return assets_.find(id) != assets_.end();
    }

    [[nodiscard]] bool remove(VoiceAssetId id)
    {
        std::lock_guard lock(mutex_);
        const auto it = assets_.find(id);
        if (it == assets_.end()) {
            return false;
        }
        used_bytes_ -= it->second->byte_size();
        assets_.erase(it);
        return true;
    }

    void clear()
    {
        std::lock_guard lock(mutex_);
        assets_.clear();
        used_bytes_ = 0U;
        next_id_ = 1U;
    }

    [[nodiscard]] std::size_t size() const
    {
        std::lock_guard lock(mutex_);
        return assets_.size();
    }

    [[nodiscard]] std::size_t used_bytes() const
    {
        std::lock_guard lock(mutex_);
        return used_bytes_;
    }

private:
    [[nodiscard]] VoiceAssetError insert_locked(
        VoiceAssetId id,
        std::shared_ptr<const VoiceAudioBuffer> audio)
    {
        if (assets_.find(id) != assets_.end()) {
            return VoiceAssetError::DuplicateId;
        }
        if (assets_.size() >= max_assets) {
            return VoiceAssetError::CapacityExceeded;
        }

        const std::size_t bytes = audio->byte_size();
        if (bytes > max_bytes || used_bytes_ > max_bytes - bytes) {
            return VoiceAssetError::CapacityExceeded;
        }

        try {
            const auto inserted = assets_.emplace(id, std::move(audio));
            if (!inserted.second) {
                return VoiceAssetError::DuplicateId;
            }
        }
        catch (const std::bad_alloc&) {
            return VoiceAssetError::AllocationFailed;
        }

        used_bytes_ += bytes;
        return VoiceAssetError::None;
    }

    mutable std::mutex mutex_;
    std::unordered_map<VoiceAssetId,
        std::shared_ptr<const VoiceAudioBuffer>> assets_;
    std::size_t used_bytes_ = 0U;
    VoiceAssetId next_id_ = 1U;
};

} // namespace mtb::audio
