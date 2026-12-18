#pragma once

#include "voice_audio_buffer.hpp"
#include "voice_speech_provider.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace mtb::audio::voice_pipeline {

enum class VoiceCacheError : std::uint8_t {
    None,
    InvalidKey,
    InvalidAudio,
    EntryTooLarge,
    AllocationFailed
};

[[nodiscard]] constexpr std::string_view
voice_cache_error_name(VoiceCacheError error) noexcept
{
    using enum VoiceCacheError;

    switch (error) {
        case None: return "None";
        case InvalidKey: return "InvalidKey";
        case InvalidAudio: return "InvalidAudio";
        case EntryTooLarge: return "EntryTooLarge";
        case AllocationFailed: return "AllocationFailed";
    }

    return "Unknown";
}

class VoiceGenerationCache final {
public:
    static constexpr std::size_t default_max_entries = 128U;
    static constexpr std::size_t default_max_bytes =
        std::size_t{128U} * 1024U * 1024U;

    explicit VoiceGenerationCache(
        std::size_t max_entries = default_max_entries,
        std::size_t max_bytes = default_max_bytes) noexcept
        : max_entries_(max_entries),
          max_bytes_(max_bytes)
    {
    }

    VoiceGenerationCache(
        const VoiceGenerationCache&) = delete;

    VoiceGenerationCache& operator=(
        const VoiceGenerationCache&) = delete;

    VoiceGenerationCache(
        VoiceGenerationCache&&) = delete;

    VoiceGenerationCache& operator=(
        VoiceGenerationCache&&) = delete;

    [[nodiscard]] static std::string make_key(
        const SpeechRequest& request,
        std::string_view provider_identity)
    {
        static_assert(
            sizeof(float) == sizeof(std::uint32_t));

        std::string key;

        key.reserve(
            provider_identity.size() +
            request.text.size() +
            request.voice_id.size() +
            request.language.size() + 45U);

        append_string(key, provider_identity);
        append_string(key, request.text);
        append_string(key, request.voice_id);
        append_string(key, request.language);

        append_value(
            key,
            std::bit_cast<std::uint32_t>(
                normalize_zero(request.pitch_semitones)));

        append_value(
            key,
            std::bit_cast<std::uint32_t>(
                normalize_zero(request.speed)));

        append_value(
            key,
            std::bit_cast<std::uint32_t>(
                normalize_zero(request.volume)));

        append_value(
            key,
            static_cast<std::uint8_t>(
                request.allow_online ? 1U : 0U));

        return key;
    }

    [[nodiscard]]
    std::shared_ptr<const VoiceAudioBuffer> find(
        std::string_view key)
    {
        if (key.empty()) {
            return nullptr;
        }

        std::lock_guard lock(mutex_);

        const auto it = entries_.find(key);

        if (it == entries_.end()) {
            ++misses_;
            return nullptr;
        }

        lru_.splice(
            lru_.begin(),
            lru_,
            it->second.position);

        ++hits_;
        return it->second.audio;
    }

    [[nodiscard]]
    std::shared_ptr<const VoiceAudioBuffer> peek(
        std::string_view key) const
    {
        if (key.empty()) {
            return nullptr;
        }

        std::lock_guard lock(mutex_);

        const auto it = entries_.find(key);

        return it != entries_.end()
            ? it->second.audio
            : nullptr;
    }

    [[nodiscard]] bool contains(
        std::string_view key) const
    {
        if (key.empty()) {
            return false;
        }

        std::lock_guard lock(mutex_);
        return entries_.contains(key);
    }

    [[nodiscard]] VoiceCacheError insert(
        std::string key,
        std::shared_ptr<const VoiceAudioBuffer> audio)
    {
        using enum VoiceCacheError;

        if (key.empty()) {
            return InvalidKey;
        }

        if (!audio || !audio->valid()) {
            return InvalidAudio;
        }

        const auto bytes = audio->byte_size();

        if (bytes > max_bytes_ || max_entries_ == 0U) {
            return EntryTooLarge;
        }

        std::lock_guard lock(mutex_);

        if (const auto existing = entries_.find(
                std::string_view(key));
            existing != entries_.end()) {

            // Promote first so eviction never removes `existing`.
            lru_.splice(
                lru_.begin(),
                lru_,
                existing->second.position);

            used_bytes_ -= existing->second.bytes;
            existing->second.audio = nullptr;
            existing->second.bytes = 0U;

            while (lru_.size() > 1U &&
                   bytes > max_bytes_ - used_bytes_) {
                evict_oldest_locked();
            }

            existing->second.audio = std::move(audio);
            existing->second.bytes = bytes;
            used_bytes_ += bytes;

            return None;
        }

        while (!lru_.empty() &&
               (entries_.size() >= max_entries_ ||
                bytes > max_bytes_ - used_bytes_)) {
            evict_oldest_locked();
        }

        try {
            const auto [it, inserted] =
                entries_.try_emplace(
                    std::move(key),
                    Entry{
                        std::move(audio),
                        bytes,
                        lru_.end()});

            if (!inserted) {
                return AllocationFailed;
            }

            try {
                lru_.push_front(it->first);
                it->second.position = lru_.begin();
                used_bytes_ += bytes;
                return None;
            }
            catch (const std::bad_alloc&) {
                entries_.erase(it);
                return AllocationFailed;
            }
        }
        catch (const std::bad_alloc&) {
            return AllocationFailed;
        }
    }

    [[nodiscard]] bool erase(std::string_view key) {
        if (key.empty()) {
            return false;
        }

        std::lock_guard lock(mutex_);

        const auto it = entries_.find(key);

        if (it == entries_.end()) {
            return false;
        }

        lru_.erase(it->second.position);
        used_bytes_ -= it->second.bytes;
        entries_.erase(it);

        return true;
    }

    void clear() {
        std::lock_guard lock(mutex_);

        lru_.clear();
        entries_.clear();
        used_bytes_ = 0U;
    }

    [[nodiscard]] std::size_t size() const {
        std::lock_guard lock(mutex_);
        return entries_.size();
    }

    [[nodiscard]] bool empty() const {
        std::lock_guard lock(mutex_);
        return entries_.empty();
    }

    [[nodiscard]] std::size_t used_bytes() const {
        std::lock_guard lock(mutex_);
        return used_bytes_;
    }

    [[nodiscard]] std::size_t available_bytes() const {
        std::lock_guard lock(mutex_);
        return max_bytes_ - used_bytes_;
    }

    [[nodiscard]] std::size_t max_entries()
        const noexcept
    {
        return max_entries_;
    }

    [[nodiscard]] std::size_t max_bytes()
        const noexcept
    {
        return max_bytes_;
    }

    [[nodiscard]] std::size_t hits() const {
        std::lock_guard lock(mutex_);
        return hits_;
    }

    [[nodiscard]] std::size_t misses() const {
        std::lock_guard lock(mutex_);
        return misses_;
    }

    [[nodiscard]] double hit_rate() const {
        std::lock_guard lock(mutex_);

        const double total =
            static_cast<double>(hits_) +
            static_cast<double>(misses_);

        return total == 0.0
            ? 0.0
            : static_cast<double>(hits_) / total;
    }

private:
    struct StringHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(
            std::string_view value) const noexcept
        {
            return std::hash<std::string_view>{}(value);
        }
    };

    struct Entry {
        std::shared_ptr<const VoiceAudioBuffer> audio;
        std::size_t bytes = 0U;
        std::list<std::string_view>::iterator position;
    };

    [[nodiscard]] static constexpr float
    normalize_zero(float value) noexcept
    {
        return value == 0.0f ? 0.0f : value;
    }

    template<typename T>
    static void append_value(
        std::string& destination,
        T value)
    {
        static_assert(
            std::is_trivially_copyable_v<T>);

        destination.append(
            reinterpret_cast<const char*>(&value),
            sizeof(T));
    }

    static void append_string(
        std::string& destination,
        std::string_view value)
    {
        append_value(
            destination,
            static_cast<std::uint64_t>(value.size()));

        destination.append(value);
    }

    void evict_oldest_locked() noexcept {
        if (lru_.empty()) {
            return;
        }

        const auto oldest_key = lru_.back();
        lru_.pop_back();

        const auto it = entries_.find(oldest_key);

        if (it != entries_.end()) {
            used_bytes_ -= it->second.bytes;
            entries_.erase(it);
        }
    }

    const std::size_t max_entries_;
    const std::size_t max_bytes_;

    mutable std::mutex mutex_;

    std::unordered_map<
        std::string,
        Entry,
        StringHash,
        std::equal_to<>>
        entries_;

    std::list<std::string_view> lru_;

    std::size_t used_bytes_ = 0U;
    std::size_t hits_ = 0U;
    std::size_t misses_ = 0U;
};

} // namespace mtb::audio::voice_pipeline