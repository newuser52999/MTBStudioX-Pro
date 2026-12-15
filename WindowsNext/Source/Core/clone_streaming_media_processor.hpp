#pragma once
#include "clone_media_output_budget.hpp"
#include "clone_media_processor_registry.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::clone {

using MediaChunkReadFn = std::function<bool(std::span<std::byte>, std::size_t&)>;
using MediaChunkWriteFn = std::function<bool(std::span<const std::byte>)>;

struct StreamingMediaRequest {
    MediaProcessRequest media;
    std::uint64_t input_size = 0U;
    std::uint64_t output_size = 0U;
    std::size_t chunk_bytes = 256U * 1024U;
};

enum class StreamingMediaError : std::uint8_t {
    None, InvalidRequest, ProviderMissing, InputReadFailed,
    ProviderFailed, OutputLimitFailed, OutputWriteFailed, Incomplete
};

using StreamingMediaTransformFn = std::function<bool(
    const StreamingMediaRequest&, const MediaChunkReadFn&,
    const MediaChunkWriteFn&)>;

// The host owns the file handles. Providers receive bounded pull/push callbacks;
// the adapter enforces declared byte counts and the aggregate output budget.
class StreamingMediaProcessor final {
public:
    explicit StreamingMediaProcessor(
        std::uint64_t max_file_bytes,
        std::uint64_t max_total_bytes) noexcept
        : max_file_bytes_(max_file_bytes), max_total_bytes_(max_total_bytes),
          max_input_file_bytes_(max_file_bytes) {}

    [[nodiscard]] bool register_provider(
        MediaProcessorKind kind, StreamingMediaTransformFn provider)
    {
        if (!provider) return false;
        return providers_.emplace(kind, std::move(provider)).second;
    }

    [[nodiscard]] StreamingMediaError process(
        const StreamingMediaRequest& request,
        const MediaChunkReadFn& source,
        const MediaChunkWriteFn& destination)
    {
        MediaOutputBudget budget(max_file_bytes_, max_total_bytes_);
        if (!source || !destination || request.media.relative_path.empty() ||
            request.chunk_bytes == 0U || request.chunk_bytes > 4U * 1024U * 1024U ||
            request.input_size > max_input_file_bytes_ || request.output_size > max_input_file_bytes_)
            return StreamingMediaError::InvalidRequest;
        const auto found = providers_.find(request.media.kind);
        if (found == providers_.end()) return StreamingMediaError::ProviderMissing;
        if (budget.begin(request.media.relative_path, request.output_size) !=
            MediaBudgetError::None)
            return StreamingMediaError::OutputLimitFailed;

        std::uint64_t input_read = 0U;
        std::uint64_t output_written = 0U;
        bool read_failed = false;
        bool write_failed = false;

        const MediaChunkReadFn bounded_read =
            [&](std::span<std::byte> target, std::size_t& count) {
                count = 0U;
                if (read_failed || target.size() > request.chunk_bytes ||
                    input_read > request.input_size) {
                    read_failed = true;
                    return false;
                }
                try {
                    if (!source(target, count) || count > target.size() ||
                        count > request.input_size - input_read) {
                        read_failed = true;
                        return false;
                    }
                    input_read += static_cast<std::uint64_t>(count);
                    return true;
                } catch (...) {
                    read_failed = true;
                    return false;
                }
            };

        const MediaChunkWriteFn bounded_write =
            [&](std::span<const std::byte> chunk) {
                if (write_failed || chunk.size() > request.chunk_bytes) {
                    write_failed = true;
                    return false;
                }
                const auto error = budget.write(chunk, [&](std::span<const std::byte> data) {
                    try { return destination(data); }
                    catch (...) { return false; }
                });
                if (error != MediaBudgetError::None) {
                    write_failed = true;
                    return false;
                }
                output_written += static_cast<std::uint64_t>(chunk.size());
                return true;
            };

        bool provider_ok = false;
        try {
            provider_ok = found->second(request, bounded_read, bounded_write);
        } catch (...) {
            provider_ok = false;
        }
        if (read_failed) return StreamingMediaError::InputReadFailed;
        if (write_failed) return StreamingMediaError::OutputWriteFailed;
        if (!provider_ok) return StreamingMediaError::ProviderFailed;
        if (input_read != request.input_size || output_written != request.output_size)
            return StreamingMediaError::Incomplete;
        if (budget.end() != MediaBudgetError::None ||
            budget.finish() != MediaBudgetError::None)
            return StreamingMediaError::OutputLimitFailed;
        return StreamingMediaError::None;
    }

private:
    struct EnumHash {
        std::size_t operator()(MediaProcessorKind value) const noexcept {
            return static_cast<std::size_t>(value);
        }
    };
    std::uint64_t max_file_bytes_;
    std::uint64_t max_total_bytes_;
    std::uint64_t max_input_file_bytes_;
    std::unordered_map<MediaProcessorKind, StreamingMediaTransformFn, EnumHash> providers_;
};

} // namespace mtb::clone
