#pragma once

#include "speech_generation_service.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <ranges>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::audio {

enum class VoiceAvailability : std::uint8_t {
    Available,
    Disabled,
    MissingModel,
    MissingProvider,
    UnsupportedHardware,
    InitialisationFailed,
    Count
};

enum class VoiceStyle : std::uint8_t {
    Neutral,
    Narration,
    Conversational,
    Dramatic,
    Whisper,
    Character,
    Custom,
    Count
};

struct VoiceCapabilities {
    bool supports_pitch = false;
    bool supports_speed = false;
    bool supports_volume = false;
    bool supports_emotion = false;
    bool supports_style = false;
    bool supports_streaming = false;
    bool supports_ssml = false;
    bool supports_multilingual = false;
};

struct VoiceDescriptor {
    std::string id;
    std::string display_name;
    std::string provider_id;
    std::string locale = "en";

    SpeechProviderKind provider_kind =
        SpeechProviderKind::Local;

    VoiceAvailability availability =
        VoiceAvailability::Disabled;

    VoiceStyle style =
        VoiceStyle::Neutral;

    VoiceCapabilities capabilities{};

    std::uint64_t model_memory_bytes = 0;

    bool enabled = true;
    bool requires_payment = false;

    [[nodiscard]] static constexpr bool valid_string(
        std::string_view value,
        std::size_t maximum_length) noexcept
    {
        if (value.empty() ||
            value.size() > maximum_length) {
            return false;
        }

        return std::ranges::none_of(
            value,
            [](char ch) noexcept {
                const auto byte =
                    static_cast<unsigned char>(ch);

                return byte < 0x20U ||
                       byte == 0x7FU;
            });
    }

    [[nodiscard]] bool valid() const noexcept {
        return valid_string(id, 128U) &&
               valid_string(display_name, 256U) &&
               valid_string(provider_id, 128U) &&
               valid_string(locale, 32U) &&

               (provider_kind ==
                    SpeechProviderKind::Local ||
                provider_kind ==
                    SpeechProviderKind::Online) &&

               static_cast<std::uint8_t>(
                   availability) <
               static_cast<std::uint8_t>(
                   VoiceAvailability::Count) &&

               static_cast<std::uint8_t>(
                   style) <
               static_cast<std::uint8_t>(
                   VoiceStyle::Count);
    }

    [[nodiscard]] constexpr bool available()
        const noexcept
    {
        return enabled &&
               availability ==
                   VoiceAvailability::Available;
    }
};

struct VoiceCatalogueFilter {
    std::string locale;
    std::string provider_id;

    std::optional<VoiceStyle> style;

    bool local_only = true;
    bool allow_online = false;
    bool allow_paid = false;

    bool available_only = true;
    bool include_language_variants = true;

    bool require_pitch = false;
    bool require_speed = false;
    bool require_emotion = false;
    bool require_streaming = false;
    bool require_ssml = false;
    bool require_volume = false;
    bool require_style = false;
    bool require_multilingual = false;
};

class VoiceCatalogue final {
public:
    static constexpr std::size_t maximum_voices =
        16'384U;

    VoiceCatalogue() = default;

    VoiceCatalogue(const VoiceCatalogue&) = delete;

    VoiceCatalogue& operator=(
        const VoiceCatalogue&) = delete;

    VoiceCatalogue(VoiceCatalogue&&) = delete;

    VoiceCatalogue& operator=(
        VoiceCatalogue&&) = delete;

    [[nodiscard]] bool register_voice(
        VoiceDescriptor voice)
    {
        if (!voice.valid()) {
            return false;
        }

        const std::unique_lock lock(mutex_);

        if (voices_.size() >= maximum_voices) {
            return false;
        }

        const auto [it, inserted] =
            index_by_key_.try_emplace(
                VoiceKey{
                    voice.provider_id,
                    voice.id
                },
                voices_.size());

        if (!inserted) {
            return false;
        }

        try {
            voices_.push_back(std::move(voice));
        } catch (...) {
            index_by_key_.erase(it);
            throw;
        }

        return true;
    }

    [[nodiscard]] bool update_voice(
        VoiceDescriptor voice)
    {
        if (!voice.valid()) {
            return false;
        }

        const std::unique_lock lock(mutex_);

        const auto found =
            index_by_key_.find(
                VoiceKeyView{
                    voice.provider_id,
                    voice.id
                });

        if (found == index_by_key_.end()) {
            return false;
        }

        voices_[found->second] = std::move(voice);

        return true;
    }

    [[nodiscard]] bool upsert_voice(
        VoiceDescriptor voice)
    {
        if (!voice.valid()) {
            return false;
        }

        const std::unique_lock lock(mutex_);

        const auto found =
            index_by_key_.find(
                VoiceKeyView{
                    voice.provider_id,
                    voice.id
                });

        if (found != index_by_key_.end()) {
            voices_[found->second] = std::move(voice);
            return true;
        }

        if (voices_.size() >= maximum_voices) {
            return false;
        }

        const auto [it, inserted] =
            index_by_key_.try_emplace(
                VoiceKey{
                    voice.provider_id,
                    voice.id
                },
                voices_.size());

        if (!inserted) {
            return false;
        }

        try {
            voices_.push_back(std::move(voice));
        } catch (...) {
            index_by_key_.erase(it);
            throw;
        }

        return true;
    }

    [[nodiscard]] bool unregister_voice(
        std::string_view provider_id,
        std::string_view voice_id)
    {
        const std::unique_lock lock(mutex_);

        const auto found =
            index_by_key_.find(
                VoiceKeyView{
                    provider_id,
                    voice_id
                });

        if (found == index_by_key_.end()) {
            return false;
        }

        const std::size_t index = found->second;
        const std::size_t last = voices_.size() - 1U;

        if (index != last) {
            const auto moved_it =
                index_by_key_.find(
                    VoiceKeyView{
                        voices_[last].provider_id,
                        voices_[last].id
                    });

            moved_it->second = index;
            voices_[index] = std::move(voices_[last]);
        }

        voices_.pop_back();
        index_by_key_.erase(found);

        return true;
    }

    [[nodiscard]] bool set_enabled(
        std::string_view provider_id,
        std::string_view voice_id,
        bool enabled)
    {
        const std::unique_lock lock(mutex_);

        const auto found =
            index_by_key_.find(
                VoiceKeyView{
                    provider_id,
                    voice_id
                });

        if (found == index_by_key_.end()) {
            return false;
        }

        voices_[found->second].enabled = enabled;

        return true;
    }

    [[nodiscard]] bool set_availability(
        std::string_view provider_id,
        std::string_view voice_id,
        VoiceAvailability availability)
    {
        if (static_cast<std::uint8_t>(
                availability) >=
            static_cast<std::uint8_t>(
                VoiceAvailability::Count)) {
            return false;
        }

        const std::unique_lock lock(mutex_);

        const auto found =
            index_by_key_.find(
                VoiceKeyView{
                    provider_id,
                    voice_id
                });

        if (found == index_by_key_.end()) {
            return false;
        }

        voices_[found->second].availability =
            availability;

        return true;
    }

    [[nodiscard]] bool contains(
        std::string_view provider_id,
        std::string_view voice_id) const
    {
        const std::shared_lock lock(mutex_);

        return index_by_key_.contains(
            VoiceKeyView{
                provider_id,
                voice_id
            });
    }

    [[nodiscard]] std::optional<VoiceDescriptor>
    get(
        std::string_view provider_id,
        std::string_view voice_id) const
    {
        const std::shared_lock lock(mutex_);

        const auto found =
            index_by_key_.find(
                VoiceKeyView{
                    provider_id,
                    voice_id
                });

        if (found == index_by_key_.end()) {
            return std::nullopt;
        }

        return voices_[found->second];
    }

    [[nodiscard]] std::optional<VoiceDescriptor>
    best_match(
        const VoiceCatalogueFilter& filter = {})
        const
    {
        const std::shared_lock lock(mutex_);

        const VoiceDescriptor* best = nullptr;

        for (const auto& voice : voices_) {
            if (!matches(voice, filter)) {
                continue;
            }

            if (best == nullptr ||
                higher_priority(voice, *best)) {
                best = &voice;
            }
        }

        if (best == nullptr) {
            return std::nullopt;
        }

        return *best;
    }

    [[nodiscard]] std::vector<VoiceDescriptor>
    list(
        const VoiceCatalogueFilter& filter = {})
        const
    {
        std::vector<VoiceDescriptor> result;

        {
            const std::shared_lock lock(mutex_);

            for (const auto& voice : voices_) {
                if (matches(voice, filter)) {
                    result.push_back(voice);
                }
            }
        }

        std::ranges::sort(
            result,
            higher_priority);

        return result;
    }

    [[nodiscard]] bool empty() const {
        const std::shared_lock lock(mutex_);

        return voices_.empty();
    }

    [[nodiscard]] std::size_t size() const {
        const std::shared_lock lock(mutex_);

        return voices_.size();
    }

    void clear() {
        const std::unique_lock lock(mutex_);

        voices_.clear();
        index_by_key_.clear();
    }

private:
    struct VoiceKey {
        std::string provider_id;
        std::string id;
    };

    struct VoiceKeyView {
        std::string_view provider_id;
        std::string_view id;
    };

    struct VoiceKeyCompare {
        using is_transparent = void;

        [[nodiscard]] static constexpr
        std::pair<std::string_view, std::string_view>
        as_views(const VoiceKey& key) noexcept
        {
            return {key.provider_id, key.id};
        }

        [[nodiscard]] static constexpr
        std::pair<std::string_view, std::string_view>
        as_views(const VoiceKeyView& key) noexcept
        {
            return {key.provider_id, key.id};
        }

        template<typename Left, typename Right>
        [[nodiscard]] constexpr bool operator()(
            const Left& left,
            const Right& right) const noexcept
        {
            return as_views(left) < as_views(right);
        }
    };

    [[nodiscard]] static bool higher_priority(
        const VoiceDescriptor& first,
        const VoiceDescriptor& second) noexcept
    {
        if (first.provider_kind !=
            second.provider_kind) {
            return static_cast<std::uint8_t>(
                       first.provider_kind) <
                   static_cast<std::uint8_t>(
                       second.provider_kind);
        }

        if (first.requires_payment !=
            second.requires_payment) {
            return !first.requires_payment;
        }

        if (first.display_name !=
            second.display_name) {
            return first.display_name <
                   second.display_name;
        }

        if (first.provider_id !=
            second.provider_id) {
            return first.provider_id <
                   second.provider_id;
        }

        return first.id < second.id;
    }

    [[nodiscard]] static constexpr char
    normalise_ascii(char ch) noexcept
    {
        if (ch >= 'A' && ch <= 'Z') {
            return static_cast<char>(
                ch - 'A' + 'a');
        }

        return ch == '_' ? '-' : ch;
    }

    [[nodiscard]] static constexpr bool
    equal_locale(
        std::string_view first,
        std::string_view second) noexcept
    {
        if (first.size() != second.size()) {
            return false;
        }

        for (std::size_t i = 0;
             i < first.size();
             ++i) {

            if (normalise_ascii(first[i]) !=
                normalise_ascii(second[i])) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]] static constexpr
    std::string_view primary_language(
        std::string_view locale) noexcept
    {
        return locale.substr(
            0,
            locale.find_first_of("-_"));
    }

    [[nodiscard]] static constexpr bool
    locale_matches(
        std::string_view voice_locale,
        std::string_view requested_locale,
        bool include_variants) noexcept
    {
        if (requested_locale.empty()) {
            return true;
        }

        if (equal_locale(
                voice_locale,
                requested_locale)) {
            return true;
        }

        if (!include_variants) {
            return false;
        }

        const auto requested_primary =
            primary_language(requested_locale);

        return !requested_primary.empty() &&
               equal_locale(
                   primary_language(voice_locale),
                   requested_primary);
    }

    [[nodiscard]] static bool matches(
        const VoiceDescriptor& voice,
        const VoiceCatalogueFilter& filter)
        noexcept
    {
        if (filter.available_only &&
            !voice.available()) {
            return false;
        }

        if (voice.provider_kind ==
                SpeechProviderKind::Online &&
            (filter.local_only ||
             !filter.allow_online)) {
            return false;
        }

        if (voice.requires_payment &&
            !filter.allow_paid) {
            return false;
        }

        if (!filter.provider_id.empty() &&
            voice.provider_id !=
                filter.provider_id) {
            return false;
        }

        if (!locale_matches(
                voice.locale,
                filter.locale,
                filter.include_language_variants)) {
            return false;
        }

        if (filter.style &&
            voice.style != *filter.style) {
            return false;
        }

        const auto& caps = voice.capabilities;

        return
            (!filter.require_pitch ||
             caps.supports_pitch) &&

            (!filter.require_speed ||
             caps.supports_speed) &&

            (!filter.require_emotion ||
             caps.supports_emotion) &&

            (!filter.require_streaming ||
             caps.supports_streaming) &&

            (!filter.require_ssml ||
             caps.supports_ssml) &&

            (!filter.require_volume ||
             caps.supports_volume) &&

            (!filter.require_style ||
             caps.supports_style) &&

            (!filter.require_multilingual ||
             caps.supports_multilingual);
    }

    mutable std::shared_mutex mutex_;

    std::vector<VoiceDescriptor> voices_;

    std::map<
        VoiceKey,
        std::size_t,
        VoiceKeyCompare>
        index_by_key_;
};

} // namespace mtb::audio
