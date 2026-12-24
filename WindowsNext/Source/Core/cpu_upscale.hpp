#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtb::upscale {
namespace resize_detail {
struct Tap {
    unsigned index;
    unsigned weight;
};
using Filter = std::vector<std::vector<Tap>>;

// Shrinking integrates a complete source footprint. Expanding interpolates
// around the pixel center. Use integer coordinates so a boundary is exact.
inline Filter filters(unsigned src, unsigned dst) {
    Filter result(dst);
    for (unsigned i = 0; i < dst; ++i) {
        auto& row = result[i];
        if (src > dst) {
            const unsigned left = i * src, right = left + src;
            for (unsigned j = left / dst; j * dst < right; ++j) {
                const auto overlap = (std::min)(right, (j + 1) * dst) - (std::max)(left, j * dst);
                row.push_back({j, overlap});
            }
        } else {
            const int scale = int(2 * dst);
            const int center = std::clamp(int((2 * i + 1) * src) - int(dst), 0, int(src - 1) * scale);
            const auto j = unsigned(center / scale);
            const auto fraction = unsigned(center % scale);
            row.push_back({j, unsigned(scale) - fraction});
            if (fraction) row.push_back({j + 1, fraction});
        }
    }
    return result;
}
} // namespace resize_detail

inline bool resize_rgba(const std::vector<std::uint8_t>& src, unsigned w, unsigned h,
                        unsigned dw, unsigned dh, std::vector<std::uint8_t>& dst) {
    if (!w || !h || !dw || !dh || w > 16384 || h > 16384 || dw > 16384 || dh > 16384) return false;
    if (src.size() != std::size_t(w) * h * 4) return false;
    try {
        const auto horizontal = resize_detail::filters(w, dw);
        const auto vertical = resize_detail::filters(h, dh);
        const bool reducing = dw < w || dh < h;
        std::vector<std::uint8_t> out(std::size_t(dw) * dh * 4);
        for (unsigned y = 0; y < dh; ++y) {
            for (unsigned x = 0; x < dw; ++x) {
                // Each axis has total weight <= 32768. Even with color and
                // alpha factors the largest sum is below 2^46.
                std::uint64_t rgb[3]{}, alpha = 0, weight = 0;
                for (auto v : vertical[y]) {
                    for (auto u : horizontal[x]) {
                        const auto* p = src.data() + (std::size_t(v.index) * w + u.index) * 4;
                        const auto area = std::uint64_t(v.weight) * u.weight;
                        weight += area;
                        alpha += area * p[3];
                        // Preserve straight-channel bilinear enlargement. For
                        // reductions weight RGB by coverage to avoid fringes.
                        const auto coverage = reducing ? area * p[3] : area;
                        for (unsigned c = 0; c < 3; ++c) rgb[c] += coverage * p[c];
                    }
                }
                auto* pixel = out.data() + (std::size_t(y) * dw + x) * 4;
                const auto divisor = reducing ? alpha : weight;
                for (unsigned c = 0; c < 3; ++c)
                    pixel[c] = divisor ? std::uint8_t((rgb[c] + divisor / 2) / divisor) : std::uint8_t{0};
                pixel[3] = std::uint8_t((alpha + weight / 2) / weight);
            }
        }
        dst.swap(out);
        return true;
    } catch (...) {
        return false;
    }
}
} // namespace mtb::upscale
