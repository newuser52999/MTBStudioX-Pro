#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtb::upscale {
inline bool resize_rgba(const std::vector<std::uint8_t>& src, unsigned w, unsigned h,
                        unsigned dw, unsigned dh, std::vector<std::uint8_t>& dst) {
    if (!w || !h || !dw || !dh || w > 16384 || h > 16384 || dw > 16384 || dh > 16384)
        return false;
    if (src.size() != std::size_t(w) * h * 4) return false;

    try {
        // A separate output preserves both in-place resizing and the failure contract.
        std::vector<std::uint8_t> out(std::size_t(dw) * dh * 4);
        struct Column {
            std::size_t left;
            std::size_t right;
            double fraction;
        };

        // Horizontal sampling depends only on x, not y. Reuse it for every row.
        std::vector<Column> columns;
        columns.reserve(dw);
        for (unsigned x = 0; x < dw; ++x) {
            const double sx = std::clamp((x + 0.5) * w / dw - 0.5, 0.0, double(w - 1));
            const auto x0 = static_cast<unsigned>(sx);
            const auto x1 = std::min(x0 + 1, w - 1);
            columns.push_back({std::size_t(x0) * 4, std::size_t(x1) * 4, sx - x0});
        }

        for (unsigned y = 0; y < dh; ++y) {
            const double sy = std::clamp((y + 0.5) * h / dh - 0.5, 0.0, double(h - 1));
            const auto y0 = static_cast<unsigned>(sy);
            const auto y1 = std::min(y0 + 1, h - 1);
            const double fy = sy - y0;
            const auto* top = src.data() + std::size_t(y0) * w * 4;
            const auto* bottom = src.data() + std::size_t(y1) * w * 4;
            auto* pixel = out.data() + std::size_t(y) * dw * 4;
            for (const auto& column : columns) {
                const double fx = column.fraction;
                // Retain the original interpolation order and rounding.
                for (unsigned c = 0; c < 4; ++c) {
                    pixel[c] = static_cast<std::uint8_t>(std::lround(
                        (double(top[column.left + c]) * (1 - fx) +
                         double(top[column.right + c]) * fx) * (1 - fy) +
                        (double(bottom[column.left + c]) * (1 - fx) +
                         double(bottom[column.right + c]) * fx) * fy));
                }
                pixel += 4;
            }
        }
        dst.swap(out);
        return true;
    } catch (...) {
        return false;
    }
}
}
