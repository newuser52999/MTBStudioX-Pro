#pragma once
// HDR10 output encoding: CPU reference for the swap-chain encode pass.
//
// Order, per pixel, at full output resolution:
//   1. scene colour, linear Rec.709, 1.0 = paper white  -> nits
//   2. roll-off of the scene to the display peak (hue kept: scaled by max channel)
//   3. Rec.709 -> Rec.2020 primaries (BT.2087 matrix), still linear
//   4. HUD composited in LINEAR light (premultiplied alpha), at hud_nits, not tone mapped
//   5. clamp to [0, display peak], then SMPTE ST 2084 (PQ) encode
// Compositing after PQ would darken half-transparent HUD edges; step 4 comes
// first for that reason. The scene must already be at output resolution (after
// upscaling), and the HUD must match it: mismatched sizes are refused rather
// than scaled.
//
// Display peak comes from the output (DXGI_OUTPUT_DESC1::MaxLuminance); this
// header does not query it. CPU only, not wired into the swap chain yet.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mtb::hdr {

struct Rgb { float r{0}, g{0}, b{0}; };
struct Rgba { float r{0}, g{0}, b{0}, a{0}; }; // premultiplied

inline constexpr double kPqMaxNits = 10000.0;

// SMPTE ST 2084 constants.
inline constexpr double kM1 = 2610.0 / 16384.0;
inline constexpr double kM2 = 2523.0 / 4096.0 * 128.0;
inline constexpr double kC1 = 3424.0 / 4096.0;
inline constexpr double kC2 = 2413.0 / 4096.0 * 32.0;
inline constexpr double kC3 = 2392.0 / 4096.0 * 32.0;

inline double pq_encode(double nits) noexcept {
    if (!std::isfinite(nits) || nits <= 0.0) return 0.0;
    const double l = std::min(nits / kPqMaxNits, 1.0);
    const double p = std::pow(l, kM1);
    return std::pow((kC1 + kC2 * p) / (1.0 + kC3 * p), kM2);
}

inline double pq_decode(double e) noexcept {
    if (!std::isfinite(e) || e <= 0.0) return 0.0;
    const double p = std::pow(std::min(e, 1.0), 1.0 / kM2);
    const double num = std::max(p - kC1, 0.0);
    return kPqMaxNits * std::pow(num / (kC2 - kC3 * p), 1.0 / kM1);
}

inline Rgb rec709_to_rec2020(const Rgb& c) noexcept {
    return Rgb{0.627404f * c.r + 0.329283f * c.g + 0.043313f * c.b,
               0.069097f * c.r + 0.919540f * c.g + 0.011362f * c.b,
               0.016391f * c.r + 0.088013f * c.g + 0.895595f * c.b};
}

struct OutputSettings {
    float paper_white_nits{200.f};   // scene 1.0
    float hud_nits{200.f};           // HUD 1.0
    float display_peak_nits{1000.f}; // from the output
    float knee{0.75f};               // roll-off starts at knee * peak, (0, 1)
};

inline bool valid(const OutputSettings& s) noexcept {
    return std::isfinite(s.paper_white_nits) && s.paper_white_nits > 0.f && std::isfinite(s.hud_nits) &&
           s.hud_nits >= 0.f && std::isfinite(s.display_peak_nits) && s.display_peak_nits > 0.f &&
           s.display_peak_nits <= static_cast<float>(kPqMaxNits) && std::isfinite(s.knee) && s.knee > 0.f &&
           s.knee < 1.f;
}

// Identity below knee*peak; above it a smooth curve with slope 1 at the knee
// that approaches the peak and never reaches past it.
inline double roll_off(double nits, double peak, double knee) noexcept {
    if (!(nits > 0.0)) return 0.0;
    const double k = knee * peak;
    if (nits <= k) return nits;
    const double range = peak - k;
    const double x = nits - k;
    // range * x / (x + range), written so a huge x cannot overflow past the peak.
    return k + range * (1.0 - range / (x + range));
}

// NaN and negatives become 0; +inf becomes the largest float, so it rolls off to the peak.
inline float sanitize(float v) noexcept {
    if (std::isnan(v) || v <= 0.f) return 0.f;
    return std::isinf(v) ? std::numeric_limits<float>::max() : v;
}

// One pixel: linear Rec.709 scene and premultiplied HUD in, PQ Rec.2020 out.
inline Rgb encode_pixel(const Rgb& scene, const Rgba& hud, const OutputSettings& s) noexcept {
    const double pw = s.paper_white_nits, peak = s.display_peak_nits;
    Rgb lin{sanitize(scene.r), sanitize(scene.g), sanitize(scene.b)};
    double r = lin.r * pw, g = lin.g * pw, b = lin.b * pw;
    const double m = std::max({r, g, b});
    if (m > 0.0) {
        const double scale = roll_off(m, peak, s.knee) / m;
        r *= scale; g *= scale; b *= scale;
    }
    const Rgb s2020 = rec709_to_rec2020(Rgb{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b)});
    const float a = std::clamp(std::isfinite(hud.a) ? hud.a : 0.f, 0.f, 1.f);
    const Rgb h2020 = rec709_to_rec2020(Rgb{sanitize(hud.r), sanitize(hud.g), sanitize(hud.b)});
    const double hn = s.hud_nits;
    const auto out = [&](double sc, double hc) {
        const double n = sc * (1.0 - a) + hc * hn;
        return static_cast<float>(pq_encode(std::clamp(n, 0.0, peak)));
    };
    return Rgb{out(s2020.r, h2020.r), out(s2020.g, h2020.g), out(s2020.b, h2020.b)};
}

// 10-bit code value for R10G10B10A2 swap chains.
inline std::uint16_t to_10bit(float e) noexcept {
    if (!std::isfinite(e) || e <= 0.f) return 0;
    if (e >= 1.f) return 1023;
    return static_cast<std::uint16_t>(std::lround(static_cast<double>(e) * 1023.0));
}

enum class EncodeStatus : std::uint8_t { Ok, InvalidSettings, SizeMismatch, InvalidSize };

// Whole frame. `hud` may be empty (no HUD); otherwise it must be width*height.
inline EncodeStatus encode_frame(int width, int height, const std::vector<Rgb>& scene,
                                 const std::vector<Rgba>& hud, const OutputSettings& s, std::vector<Rgb>& out) {
    if (!valid(s)) return EncodeStatus::InvalidSettings;
    if (width <= 0 || height <= 0) return EncodeStatus::InvalidSize;
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (scene.size() != n || (!hud.empty() && hud.size() != n)) return EncodeStatus::SizeMismatch;
    std::vector<Rgb> result(n);
    for (std::size_t i = 0; i < n; ++i) result[i] = encode_pixel(scene[i], hud.empty() ? Rgba{} : hud[i], s);
    out = std::move(result);
    return EncodeStatus::Ok;
}

} // namespace mtb::hdr
