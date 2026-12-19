#pragma once
#include "clone_source_importer.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::clone {

enum class MediaProcessorKind : std::uint8_t {
    Video, Audio, ThreeDModel, Animation
};
enum class MediaProcessError : std::uint8_t {
    None, UnsupportedKind, ProviderMissing, ProviderFailed, EmptyOutput
};
struct MediaProcessRequest {
    MediaProcessorKind kind = MediaProcessorKind::Video;
    std::string relative_path;
};
struct MediaProcessResult {
    MediaProcessError error = MediaProcessError::None;
    std::vector<std::byte> output;
    [[nodiscard]] explicit operator bool() const noexcept {
        return error == MediaProcessError::None;
    }
};
using MediaTransformFn = std::function<bool(
    const MediaProcessRequest&, std::span<const std::byte>,
    std::vector<std::byte>&)>;

// Providers are explicitly registered by the host application. No fake AI
// implementation or silent byte-copy fallback is supplied.
class CloneMediaProcessorRegistry final {
public:
    [[nodiscard]] bool register_provider(
        MediaProcessorKind kind, MediaTransformFn provider)
    {
        if (!provider) return false;
        return providers_.emplace(kind, std::move(provider)).second;
    }

    [[nodiscard]] bool has_provider(MediaProcessorKind kind) const noexcept {
        return providers_.find(kind) != providers_.end();
    }

    [[nodiscard]] MediaProcessResult process(
        const MediaProcessRequest& request,
        std::span<const std::byte> input) const noexcept
    {
        MediaProcessResult result;
        const auto found = providers_.find(request.kind);
        if (found == providers_.end()) {
            result.error = MediaProcessError::ProviderMissing;
            return result;
        }
        try {
            if (!found->second(request, input, result.output)) {
                result.output.clear();
                result.error = MediaProcessError::ProviderFailed;
                return result;
            }
            if (result.output.empty() && !input.empty()) {
                result.error = MediaProcessError::EmptyOutput;
                return result;
            }
            return result;
        } catch (...) {
            result.output.clear();
            result.error = MediaProcessError::ProviderFailed;
            return result;
        }
    }

    [[nodiscard]] static bool requires_provider(ImportedFileKind kind) noexcept {
        return kind == ImportedFileKind::Video ||
               kind == ImportedFileKind::Audio ||
               kind == ImportedFileKind::ThreeDModel ||
               kind == ImportedFileKind::Animation;
    }

    [[nodiscard]] static MediaProcessorKind processor_kind(
        ImportedFileKind kind) noexcept
    {
        switch (kind) {
        case ImportedFileKind::Video: return MediaProcessorKind::Video;
        case ImportedFileKind::Audio: return MediaProcessorKind::Audio;
        case ImportedFileKind::ThreeDModel: return MediaProcessorKind::ThreeDModel;
        default: return MediaProcessorKind::Animation;
        }
    }

private:
    struct EnumHash {
        std::size_t operator()(MediaProcessorKind value) const noexcept {
            return static_cast<std::size_t>(value);
        }
    };
    std::unordered_map<MediaProcessorKind, MediaTransformFn, EnumHash> providers_;
};

} // namespace mtb::clone
