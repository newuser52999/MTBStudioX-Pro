// Build with the baseline header provided via -I<directory>.
// The baseline header must rename namespace mtb::upscale to baseline::upscale.
#include "cpu_upscale_baseline.hpp"
#include "../Source/Core/cpu_upscale.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

using Pixels = std::vector<std::uint8_t>;
using Resize = bool (*)(const Pixels&, unsigned, unsigned, unsigned, unsigned, Pixels&);
using Clock = std::chrono::steady_clock;

static double run(Resize resize, const Pixels& src, unsigned w, unsigned h,
                  unsigned dw, unsigned dh, Pixels& out) {
    const auto start = Clock::now();
    if (!resize(src, w, h, dw, dh, out)) return -1;
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static bool compare(unsigned w, unsigned h, unsigned dw, unsigned dh) {
    Pixels src(std::size_t(w) * h * 4), old_out, new_out;
    std::uint32_t seed = 0x1234abcdU;
    for (auto& value : src) {
        seed = seed * 1664525U + 1013904223U;
        value = static_cast<std::uint8_t>(seed >> 24U);
    }
    std::vector<double> old_times, new_times;
    // Warm up both implementations and verify equal output before timing.
    if (run(baseline::upscale::resize_rgba, src, w, h, dw, dh, old_out) < 0 ||
        run(mtb::upscale::resize_rgba, src, w, h, dw, dh, new_out) < 0 ||
        old_out != new_out) return false;
    for (unsigned i = 0; i < 7; ++i) {
        double a, b;
        // Alternate order to limit systematic warm-cache bias.
        if (i % 2 == 0) {
            a = run(baseline::upscale::resize_rgba, src, w, h, dw, dh, old_out);
            b = run(mtb::upscale::resize_rgba, src, w, h, dw, dh, new_out);
        } else {
            b = run(mtb::upscale::resize_rgba, src, w, h, dw, dh, new_out);
            a = run(baseline::upscale::resize_rgba, src, w, h, dw, dh, old_out);
        }
        if (a < 0 || b < 0 || old_out != new_out) return false;
        old_times.push_back(a);
        new_times.push_back(b);
    }
    std::sort(old_times.begin(), old_times.end());
    std::sort(new_times.begin(), new_times.end());
    const double a = old_times[old_times.size() / 2], b = new_times[new_times.size() / 2];
    std::cout << w << 'x' << h << " -> " << dw << 'x' << dh
              << ": baseline " << a << " ms, optimized " << b
              << " ms, reduction " << 100.0 * (a - b) / a
              << "%, speedup " << a / b << "x (pixel match)\n";
    return true;
}

int main() {
    std::cout << std::fixed << std::setprecision(2);
    return compare(640, 360, 1280, 720) &&
           compare(1280, 720, 1920, 1080) &&
           compare(1920, 1080, 3840, 2160) &&
           compare(1920, 1080, 640, 360) ? 0 : 1;
}
