#pragma once

#include "cpu_upscale.hpp"
#include "mtb_fsr_provider.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::lsr {

// Host-owned, tightly packed SDR RGBA8 frames. Existing cpu_upscale.hpp
// does byte-domain bilinear resampling: no HDR, temporal reconstruction,
// tone mapping, sharpening, GPU readback/upload or SDK execution.
// Single render-thread owner; no external callbacks or persistent frame pointers.
class CpuRgba8Bridge final {
public:
    using Pixels = std::vector<std::uint8_t>;

    // Cap logical input plus replacement output bytes, not total process
    // memory (old destination capacity and resize scratch are additional).
    static constexpr std::uint64_t default_frame_byte_budget = 256ULL * 1024ULL * 1024ULL;
    static constexpr std::uint32_t max_dimension = 16384u; // existing resize_rgba contract

    explicit CpuRgba8Bridge(std::uint64_t frame_byte_budget = default_frame_byte_budget)
        : frame_byte_budget_(frame_byte_budget),
          provider_([this](const ProviderConfig&, const FrameDispatchParams& frame) {
              return execute(frame);
          }) {}

    CpuRgba8Bridge(const CpuRgba8Bridge&) = delete;
    CpuRgba8Bridge& operator=(const CpuRgba8Bridge&) = delete;
    CpuRgba8Bridge(CpuRgba8Bridge&&) = delete;
    CpuRgba8Bridge& operator=(CpuRgba8Bridge&&) = delete;

    [[nodiscard]] Result<void> initialize(const AdapterProfile& profile, const ProviderConfig& config) {
        if (config.hdr_input_linear || config.sharpness != 0.0f) {
            return fail(LsrErrorCode::InvalidArgument,
                        "CPU RGBA8 bridge requires SDR input and zero sharpening.");
        }
        if (auto valid = validate_budget(config.max_render_resolution, config.output_resolution); !valid)
            return valid;
        return provider_.initialize_with_profile(profile, config);
    }

    [[nodiscard]] Result<void> set_quality_mode(QualityMode mode) {
        return provider_.set_quality_mode(mode);
    }

    [[nodiscard]] Result<void> resize_output(Resolution2D output, Resolution2D max_render) {
        if (!provider_.initialized())
            return fail(LsrErrorCode::InvalidState, "CPU bridge is not initialized.");
        if (auto valid = validate_budget(max_render, output); !valid) return valid;
        return provider_.resize_output(output, max_render);
    }

    void request_temporal_reset() noexcept { provider_.request_temporal_reset(); }

    // Source and destination may be the same vector. On success the
    // destination is replaced; on a rejected frame or resize failure it is
    // unchanged. Pointers to input and output exist only during this call.
    [[nodiscard]] Result<void> dispatch(const FrameDispatchParams& frame,
                                        const Pixels& src, Pixels& dst) {
        if (bound_ != nullptr)
            return fail(LsrErrorCode::InvalidState, "CPU bridge dispatch is already active.");
        if (!provider_.initialized())
            return fail(LsrErrorCode::InvalidState, "CPU bridge is not initialized.");
        BoundFrame current{src, dst};
        bound_ = &current;
        const ClearBinding clear{bound_};
        return provider_.dispatch(frame);
    }

    void shutdown() noexcept { provider_.shutdown(); }
    [[nodiscard]] bool initialized() const noexcept { return provider_.initialized(); }
    [[nodiscard]] const ProviderTelemetry& telemetry() const noexcept { return provider_.telemetry(); }
    [[nodiscard]] const CompatibilityReport& compatibility() const noexcept { return provider_.compatibility(); }

private:
    struct BoundFrame { const Pixels& source; Pixels& destination; };
    struct ClearBinding {
        BoundFrame*& slot;
        ~ClearBinding() { slot = nullptr; }
    };

    [[nodiscard]] static Result<void> fail(LsrErrorCode code, std::string message) {
        return Result<void>::make_error({code, 0, std::move(message)});
    }

    [[nodiscard]] static constexpr bool valid_size(Resolution2D size) noexcept {
        return size.valid() && size.width <= max_dimension && size.height <= max_dimension;
    }

    // Called only after valid_size(): bounded by 16384^2 * 4.
    [[nodiscard]] static constexpr std::uint64_t rgba_bytes(Resolution2D size) noexcept {
        return static_cast<std::uint64_t>(size.width) * size.height * 4u;
    }

    [[nodiscard]] Result<void> validate_budget(Resolution2D input, Resolution2D output) const {
        if (!valid_size(input) || !valid_size(output))
            return fail(LsrErrorCode::UnsupportedResolution, "RGBA8 dimensions must be within 1..16384.");
        const auto source_bytes = rgba_bytes(input);
        const auto output_bytes = rgba_bytes(output);
        if (source_bytes > frame_byte_budget_ || output_bytes > frame_byte_budget_ - source_bytes)
            return fail(LsrErrorCode::UnsupportedResolution, "CPU frame exceeds the configured byte budget.");
        return {};
    }

    [[nodiscard]] Result<void> execute(const FrameDispatchParams& frame) {
        if (!bound_)
            return fail(LsrErrorCode::InvalidState, "No host CPU frame is bound.");
        const auto& gpu = frame.resources;
        if (gpu.command_list || gpu.unresolved_color || gpu.depth_buffer || gpu.motion_vectors ||
            gpu.output_color || gpu.reactive_mask || gpu.transparency_mask || gpu.exposure_texture)
            return fail(LsrErrorCode::InvalidArgument, "CPU bridge cannot consume or write GPU resources.");
        if (frame.jitter.x != 0.0f || frame.jitter.y != 0.0f || frame.exposure_value != 1.0f)
            return fail(LsrErrorCode::InvalidArgument, "CPU spatial bridge requires unjittered, pre-exposed input.");
        if (auto valid = validate_budget(frame.render_resolution, frame.output_resolution); !valid)
            return valid;
        if (bound_->source.size() != rgba_bytes(frame.render_resolution))
            return fail(LsrErrorCode::InvalidArgument, "Source must be tightly packed RGBA8 with exact byte count.");

        // resize_rgba allocates a temporary and swaps on success, including for
        // src == dst; on false it leaves the caller's destination untouched.
        if (!mtb::upscale::resize_rgba(bound_->source,
                                      frame.render_resolution.width, frame.render_resolution.height,
                                      frame.output_resolution.width, frame.output_resolution.height,
                                      bound_->destination)) {
            return fail(LsrErrorCode::DispatchFailed, "Existing CPU RGBA resizer failed.");
        }
        return {};
    }

    const std::uint64_t frame_byte_budget_;
    BoundFrame* bound_{nullptr};
    MtbLsrProProvider provider_;
};

} // namespace mtb::lsr
