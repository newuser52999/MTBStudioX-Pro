#include "../Source/Core/cpu_upscale.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Independent, direct per-pixel reference for the pre-optimization algorithm.
static std::vector<std::uint8_t> reference(const std::vector<std::uint8_t>& src,
                                           unsigned w, unsigned h, unsigned dw, unsigned dh) {
    std::vector<std::uint8_t> out(std::size_t(dw) * dh * 4);
    for (unsigned y = 0; y < dh; ++y) {
        for (unsigned x = 0; x < dw; ++x) {
            const double sx = std::clamp((x + 0.5) * w / dw - 0.5, 0.0, double(w - 1));
            const double sy = std::clamp((y + 0.5) * h / dh - 0.5, 0.0, double(h - 1));
            const auto x0 = static_cast<unsigned>(sx);
            const auto y0 = static_cast<unsigned>(sy);
            const auto x1 = std::min(x0 + 1, w - 1);
            const auto y1 = std::min(y0 + 1, h - 1);
            const double fx = sx - x0, fy = sy - y0;
            for (unsigned c = 0; c < 4; ++c) {
                auto p = [&](unsigned a, unsigned b) {
                    return double(src[(std::size_t(b) * w + a) * 4 + c]);
                };
                out[(std::size_t(y) * dw + x) * 4 + c] =
                    static_cast<std::uint8_t>(std::lround(
                        (p(x0, y0) * (1 - fx) + p(x1, y0) * fx) * (1 - fy) +
                        (p(x0, y1) * (1 - fx) + p(x1, y1) * fx) * fy));
            }
        }
    }
    return out;
}

int main() {
    using mtb::upscale::resize_rgba;
    std::vector<std::uint8_t> a{0, 0, 0, 255, 200, 200, 200, 255}, b;
    if (!resize_rgba(a, 2, 1, 3, 1, b) || b.size() != 12 || b[4] != 100 || b[7] != 255)
        return 1;
    const auto old = b;
    if (resize_rgba(a, 0, 1, 3, 1, b) || b != old) return 2;
    if (resize_rgba(a, 2, 1, 0, 1, b) || b != old) return 3;
    if (resize_rgba(a, 2, 1, 16385, 1, b) || b != old) return 4;
    if (resize_rgba(a, 1, 1, 3, 1, b) || b != old) return 5;

    // 3,960 varied scale combinations (including one-pixel axes and alpha).
    std::uint32_t random = 0x1234abcdU;
    for (unsigned h = 1; h <= 5; ++h) {
        for (unsigned w = 1; w <= 8; ++w) {
            std::vector<std::uint8_t> src(std::size_t(w) * h * 4);
            for (auto& value : src) {
                random = random * 1664525U + 1013904223U;
                value = static_cast<std::uint8_t>(random >> 24U);
            }
            for (unsigned dh = 1; dh <= 9; ++dh) {
                for (unsigned dw = 1; dw <= 11; ++dw) {
                    if (!resize_rgba(src, w, h, dw, dh, b) || b != reference(src, w, h, dw, dh))
                        return 6;
                }
            }
        }
    }
    const auto expected = reference(a, 2, 1, 7, 5);
    if (!resize_rgba(a, 2, 1, 7, 5, a) || a != expected) return 7;
    return 0;
}
