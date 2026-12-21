// Copyright 2026 MTBSTUDIOX
// Model-neutral, local CPU image preparation.
// Concept reference: DeepSeek Janus image_processing_vlm.py,
// Git blob 367dee106453669e94f91cd364228fbbfa38e8bf (MIT; notice in docs).
// This is NOT Janus-compatible bicubic/antialiased preprocessing.
#pragma once
#include "cpu_upscale.hpp"
#include "image_budget.hpp"
#include "image_fit.hpp"
#include "rgba_image.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <type_traits>
#include <limits>
#include <vector>

namespace mtb::images {

struct ImageTensorSpec {
    unsigned side{0};
    unsigned minimum_extent{1};
    std::array<std::uint8_t, 3> padding{127, 127, 127};
    bool normalize{false};
    std::array<float, 3> mean{0.0f, 0.0f, 0.0f};
    std::array<float, 3> stddev{1.0f, 1.0f, 1.0f};
};

struct ImageTensorGeometry {
    unsigned width{0}, height{0}, left{0}, top{0};
};

enum class ImageTensorStatus {
    Ready, InvalidInput, InvalidSpec, BudgetExceeded, ResizeFailed, AllocationFailed
};

// Nearest-pixel contain geometry, odd padding goes to right/bottom.
// Reject an unmet minimum rather than silently distort the aspect ratio.
[[nodiscard]] inline bool tensor_geometry(unsigned w, unsigned h,
    const ImageTensorSpec& spec, ImageTensorGeometry& out) noexcept {
    if (!image_bytes(w, h) || !image_bytes(spec.side, spec.side) ||
        !spec.minimum_extent || spec.minimum_extent > spec.side) return false;
    FitResult fit;
    if (!fit_image(w, h, spec.side, spec.side, FitMode::contain, fit)) return false;
    const auto width = static_cast<unsigned>((std::clamp)(
        std::round(fit.destination.width), 1.0, static_cast<double>(spec.side)));
    const auto height = static_cast<unsigned>((std::clamp)(
        std::round(fit.destination.height), 1.0, static_cast<double>(spec.side)));
    if (width < spec.minimum_extent || height < spec.minimum_extent) return false;
    out = {width, height, (spec.side - width) / 2, (spec.side - height) / 2};
    return true;
}

[[nodiscard]] inline bool valid_tensor_normalization(const ImageTensorSpec& spec) noexcept {
    if (!spec.normalize) return true;
    constexpr double limit = static_cast<double>((std::numeric_limits<float>::max)());
    for (std::size_t c = 0; c < 3; ++c) {
        const double m = spec.mean[c], s = spec.stddev[c];
        if (!std::isfinite(m) || !std::isfinite(s) || s <= 0.0) return false;
        if (std::abs(-m / s) > limit || std::abs((1.0 - m) / s) > limit) return false;
    }
    return true;
}

namespace detail {
// The raw native Float32 byte representation is written without casting byte
// storage to float*, and without a second full-size conversion allocation.
template <typename T>
inline void store_sample(T* dst, std::size_t i, float value) noexcept {
    if constexpr (std::is_same_v<T,float>) dst[i] = value;
    else std::memcpy(dst + i * sizeof(float), &value, sizeof(float));
}

// available_bytes is an allowance supplied by the existing shared UMA owner,
// not installed RAM. Caller serializes admission with other allocations and
// retains ownership/accounting of source and returned tensor. This helper cannot
// reserve or evict from the shared ledger. It additionally conservatively charges
// the old destination capacity and uses the existing image_budget policy:
// 3*source RGBA + 4*square RGBA covers one resized RGBA and one float RGB tensor.
// Output is planar RGB float32 [3, side, side], not a provider/model execution.
// Alpha is ignored: callers needing compositing must perform it before calling.
// Padding is explicitly RGB, followed by the same normalization as image pixels.
template <typename T>
[[nodiscard]] inline ImageTensorStatus prepare_tensor(
    const RgbaImage& source, const ImageTensorSpec& spec,
    std::uint64_t available_bytes, std::vector<T>& output,
    ImageTensorGeometry& geometry) noexcept {
    static_assert(std::is_same_v<T,float> || std::is_same_v<T,std::uint8_t>);
    constexpr std::size_t stride = sizeof(float) / sizeof(T);
    const auto src_bytes = image_bytes(source.width, source.height);
    if (!src_bytes || source.pixels.size() != src_bytes) return ImageTensorStatus::InvalidInput;
    ImageTensorGeometry plan;
    if (!tensor_geometry(source.width, source.height, spec, plan) ||
        !valid_tensor_normalization(spec)) return ImageTensorStatus::InvalidSpec;
    const auto square_bytes = image_bytes(spec.side, spec.side);
    // Bound a single tensor independently of the supplied UMA allowance.
    constexpr std::uint64_t max_tensor_bytes = 256ULL * 1024 * 1024;
    if (square_bytes * 3 > max_tensor_bytes ||
        output.capacity() > (std::numeric_limits<std::uint64_t>::max)() / sizeof(T) ||
        !image_budget(source.width, source.height, spec.side, spec.side,
            available_bytes, static_cast<std::uint64_t>(output.capacity()) * sizeof(T)))
        return ImageTensorStatus::BudgetExceeded;
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    try {
        std::vector<std::uint8_t> scaled;
        const auto* pixels = &source.pixels;
        if (source.width != plan.width || source.height != plan.height) {
            if (!upscale::resize_rgba(source.pixels, source.width, source.height,
                                      plan.width, plan.height, scaled))
                return ImageTensorStatus::ResizeFailed;
            pixels = &scaled;
        }
        const std::size_t plane = static_cast<std::size_t>(spec.side) * spec.side;
        std::vector<T> staged(plane * 3 * stride);
        const auto convert = [&spec](std::uint8_t v, std::size_t c) noexcept {
            double unit = static_cast<double>(v) / 255.0;
            if (spec.normalize) unit = (unit - spec.mean[c]) / spec.stddev[c];
            return static_cast<float>(unit);
        };
        for (std::size_t c = 0; c < 3; ++c) {
            auto* dst = staged.data() + c * plane * stride;
            const float pad = convert(spec.padding[c], c);
            if constexpr (std::is_same_v<T,float>) std::fill_n(dst, plane, pad);
            else for (std::size_t i = 0; i < plane; ++i) store_sample(dst, i, pad);
            for (unsigned y = 0; y < plan.height; ++y) {
                const auto row = static_cast<std::size_t>(y) * plan.width;
                const auto dest_row = static_cast<std::size_t>(y + plan.top) * spec.side + plan.left;
                for (unsigned x = 0; x < plan.width; ++x)
                    store_sample(dst, dest_row + x, convert((*pixels)[(row + x) * 4 + c], c));
            }
        }
        output.swap(staged);
        geometry = plan;
        return ImageTensorStatus::Ready;
    } catch (...) {
        return ImageTensorStatus::AllocationFailed;
    }
}
} // namespace detail

[[nodiscard]] inline ImageTensorStatus prepare_image_tensor(
    const RgbaImage& source, const ImageTensorSpec& spec,
    std::uint64_t available_bytes, std::vector<float>& output,
    ImageTensorGeometry& geometry) noexcept {
    return detail::prepare_tensor(source, spec, available_bytes, output, geometry);
}

// Native IEEE Float32 bytes, in the same planar RGB order as the float API.
// For in-process inference only; not a portable serialized asset format.
[[nodiscard]] inline ImageTensorStatus prepare_image_tensor_bytes(
    const RgbaImage& source, const ImageTensorSpec& spec,
    std::uint64_t available_bytes, std::vector<std::uint8_t>& output,
    ImageTensorGeometry& geometry) noexcept {
    return detail::prepare_tensor(source, spec, available_bytes, output, geometry);
}
} // namespace mtb::images
