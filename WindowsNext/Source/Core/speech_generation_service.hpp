#pragma once
#include "audio_asset_importer.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::audio {
enum class SpeechProviderKind : std::uint8_t { Local, Online };
enum class SpeechRoutingMode : std::uint8_t { LocalOnly, LocalFirst, OnlineApproved };

struct SpeechRequest {
    std::string text;
    std::string locale = "en";
    std::string voice_id;
    std::string output_name = "speech.wav";
};

struct SpeechSynthesisResult {
    AudioImportResult audio;
    SpeechProviderKind provider = SpeechProviderKind::Local;
    bool used_online = false;
    explicit operator bool() const { return static_cast<bool>(audio); }
};

class SpeechProvider {
public:
    virtual ~SpeechProvider() = default;
    virtual SpeechProviderKind kind() const = 0;
    virtual bool available() const = 0;
    virtual bool synthesize(const SpeechRequest& request,
                            std::vector<std::uint8_t>& encoded_audio) = 0;
};

// Provider adapter boundary: this layer does not bundle a cloud service or
// pretend to synthesize speech. Concrete local/online providers implement it.
class SpeechGenerationService {
    SpeechProvider* local_ = nullptr;
    SpeechProvider* online_ = nullptr;
    SpeechRoutingMode mode_ = SpeechRoutingMode::LocalOnly;
    bool online_approved_ = false;

    static bool valid_output_name(const std::string& name)
    {
        if (name.size() < 5U || name.size() > 128U ||
            name.find('/') != std::string::npos ||
            name.find('\\') != std::string::npos ||
            name.find(':') != std::string::npos ||
            name == "." || name == "..") {
            return false;
        }

        for (const unsigned char ch : name) {
            if (ch < 32U || ch == 127U) {
                return false;
            }
        }

        const auto suffix = name.substr(name.size() - 4U);
        return suffix == ".wav" || suffix == ".WAV" ||
               suffix == ".Wav" || suffix == ".wAV";
    }

    static bool valid_request(const SpeechRequest& request)
    {
        return !request.text.empty() && request.text.size() <= 16384U &&
               !request.locale.empty() && request.locale.size() <= 32U &&
               !request.voice_id.empty() && request.voice_id.size() <= 128U &&
               valid_output_name(request.output_name);
    }

    // A failing discovery probe makes only that provider unavailable.
    // LocalFirst may still try the explicitly approved online route.
    static bool ready(SpeechProvider* provider,
                      SpeechProviderKind expected_kind) noexcept
    {
        try {
            return provider && provider->available() &&
                   provider->kind() == expected_kind;
        } catch (...) {
            return false;
        }
    }

    SpeechSynthesisResult run(SpeechProvider& provider,
                              const SpeechRequest& request,
                              SpeechProviderKind expected_kind) const noexcept
    {
        SpeechSynthesisResult result;
        try {
            const auto actual_kind = provider.kind();
            if (actual_kind != expected_kind) {
                return result;
            }

            result.provider = actual_kind;
            result.used_online = actual_kind == SpeechProviderKind::Online;

            std::vector<std::uint8_t> bytes;
            if (!provider.synthesize(request, bytes) || bytes.empty()) {
                return result;
            }

            result.audio =
                AudioAssetImporter::import_bytes(request.output_name, bytes);
            return result;
        } catch (...) {
            // Provider implementations are third-party boundaries. A
            // provider failure must not terminate the editor or runtime.
            return {};
        }
    }

public:
    void set_local_provider(SpeechProvider* provider) { local_ = provider; }
    void set_online_provider(SpeechProvider* provider) { online_ = provider; }

    void set_routing_mode(SpeechRoutingMode mode) { mode_ = mode; }
    SpeechRoutingMode routing_mode() const { return mode_; }

    void approve_online(bool approved) { online_approved_ = approved; }
    bool online_approved() const { return online_approved_; }

    SpeechSynthesisResult generate(const SpeechRequest& request) const noexcept
    {
        try {
            if (!valid_request(request)) {
                return {};
            }

            if (mode_ == SpeechRoutingMode::LocalOnly) {
                if (!ready(local_, SpeechProviderKind::Local)) {
                    return {};
                }
                return run(*local_, request, SpeechProviderKind::Local);
            }

            if (mode_ == SpeechRoutingMode::LocalFirst) {
                if (ready(local_, SpeechProviderKind::Local)) {
                    auto local_result =
                        run(*local_, request, SpeechProviderKind::Local);
                    if (local_result) {
                        return local_result;
                    }
                }
            } else if (mode_ != SpeechRoutingMode::OnlineApproved) {
                // Reject invalid enum values; never treat them as permission
                // to route online.
                return {};
            }

            // Online generation, including LocalFirst fallback, always
            // requires explicit user approval.
            if (!online_approved_ ||
                !ready(online_, SpeechProviderKind::Online)) {
                return {};
            }

            return run(*online_, request, SpeechProviderKind::Online);
        } catch (...) {
            return {};
        }
    }
};
} // namespace mtb::audio
