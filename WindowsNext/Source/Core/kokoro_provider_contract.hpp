#pragma once
#include "clone_streaming_media_processor.hpp"
#include <cstdint>
#include <string>
#include <string_view>

namespace mtb::audio::kokoro {

enum class KokoroRequestError : std::uint8_t {
    None, EmptyText, TextTooLong, InvalidLanguage, InvalidVoice,
    InvalidSpeed, InvalidOutputPath, UnsupportedSampleRate
};

struct KokoroSynthesisRequest {
    std::string text;
    std::string language = "a";
    std::string voice;
    float speed = 1.0F;
    std::uint32_t sample_rate = 24000U;
    std::string relative_output_path;
};

struct KokoroOutputInfo {
    std::uint32_t sample_rate = 0U;
    std::uint16_t channels = 0U;
    std::uint16_t bits_per_sample = 0U;
    std::uint64_t data_bytes = 0U;
};

// Validates the local-worker contract only. This is not an inference engine;
// the host must explicitly install/configure Kokoro and register a worker.
class KokoroProviderContract final {
public:
    [[nodiscard]] static KokoroRequestError validate(
        const KokoroSynthesisRequest& request) noexcept
    {
        if (request.text.empty()) return KokoroRequestError::EmptyText;
        if (request.text.size() > 100000U) return KokoroRequestError::TextTooLong;
        if (request.language.empty() || request.language.size() > 8U)
            return KokoroRequestError::InvalidLanguage;
        for (const char ch : request.language)
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  ch == '-' || ch == '_'))
                return KokoroRequestError::InvalidLanguage;
        if (request.voice.empty() || request.voice.size() > 64U)
            return KokoroRequestError::InvalidVoice;
        for (const char ch : request.voice)
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
                return KokoroRequestError::InvalidVoice;
        if (!(request.speed >= 0.5F && request.speed <= 2.0F))
            return KokoroRequestError::InvalidSpeed;
        if (request.sample_rate != 24000U)
            return KokoroRequestError::UnsupportedSampleRate;
        if (request.relative_output_path.empty() ||
            request.relative_output_path.size() > 240U ||
            request.relative_output_path.find("..") != std::string::npos ||
            request.relative_output_path.find(':') != std::string::npos ||
            request.relative_output_path.front() == '/' ||
            request.relative_output_path.front() == '\\')
            return KokoroRequestError::InvalidOutputPath;
        return KokoroRequestError::None;
    }

    [[nodiscard]] static bool validate_output(const KokoroOutputInfo& output) noexcept
    {
        return output.sample_rate == 24000U &&
               output.channels >= 1U && output.channels <= 2U &&
               output.bits_per_sample == 16U &&
               output.data_bytes > 0U;
    }

    [[nodiscard]] static constexpr std::uint32_t default_sample_rate = 24000U;
    [[nodiscard]] static constexpr bool enabled_by_default = false;
};

} // namespace mtb::audio::kokoro
