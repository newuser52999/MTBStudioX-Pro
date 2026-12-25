#pragma once
// HDR output decision: SDR or HDR10, from queried display facts only.
//
// The facts come from the live output and swap chain on Windows
// (dx12_hdr_output_probe.hpp: IDXGIOutput6::GetDesc1 and
// IDXGISwapChain3::CheckColorSpaceSupport). Nothing is assumed: a fact that
// was not queried stays "unknown" and keeps the output in SDR.
//
// HDR10 needs all of:
//   - the user asked for HDR,
//   - the output was queried (DXGI_OUTPUT_DESC1 read),
//   - the output itself is in HDR mode (its colour space is
//     DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020, i.e. Windows HDR is on),
//   - the swap chain reports PRESENT support for that colour space with the
//     10-bit back-buffer format (DXGI_FORMAT_R10G10B10A2_UNORM); support
//     reported by an 8-bit chain does not count.
// Otherwise the decision is SDR (R8G8B8A8_UNORM, G22_NONE_P709) with a reason.
//
// The peak handed to hdr_output.hpp is the output's MaxLuminance when it is
// plausible. Displays and drivers do report nonsense (0, NaN, 10^6); then the
// peak falls back to kFallbackPeakNits and the reason says so, so the status
// line never presents a made-up number as the display's.

#include "hdr_output.hpp"

#include <cmath>
#include <cstdint>
#include <string>

namespace mtb::hdr {

// Mirrors the two DXGI_COLOR_SPACE_TYPE values this decision uses; any other
// reported value is Other (for example scRGB or YCbCr spaces).
enum class OutputColorSpace : std::uint8_t { Unknown, SdrG22P709, Hdr10G2084P2020, Other };
enum class SwapFormat : std::uint8_t { Rgba8Unorm, Rgb10A2Unorm };
enum class OutputMode : std::uint8_t { Sdr, Hdr10 };

enum class HdrReason : std::uint8_t {
    Hdr10Active,
    UserDisabled,
    OutputNotQueried,
    OutputInSdrMode,
    OutputColorSpaceUnsupported,
    SwapChainNotQueried,
    SwapChain8Bit,      // PQ support was asked of an 8-bit chain, which cannot carry HDR10
    SwapChainRefusesPq,
    Hdr10FallbackPeak, // HDR10 on, but MaxLuminance was implausible
};

struct DisplayFacts {
    bool output_queried{false};
    OutputColorSpace color_space{OutputColorSpace::Unknown};
    float max_luminance{0.f};            // DXGI_OUTPUT_DESC1::MaxLuminance, nits
    float min_luminance{0.f};            // DXGI_OUTPUT_DESC1::MinLuminance
    float max_full_frame_luminance{0.f}; // DXGI_OUTPUT_DESC1::MaxFullFrameLuminance
    bool swap_chain_queried{false};
    bool swap_chain_pq_present{false};   // CheckColorSpaceSupport(G2084_P2020) & PRESENT
    SwapFormat swap_chain_format{SwapFormat::Rgba8Unorm}; // back-buffer format of the chain asked
};

struct HdrPreferences {
    bool hdr_requested{false};
    float paper_white_nits{200.f};
    float hud_nits{200.f};
};

struct HdrDecision {
    OutputMode mode{OutputMode::Sdr};
    SwapFormat format{SwapFormat::Rgba8Unorm};
    OutputColorSpace color_space{OutputColorSpace::SdrG22P709};
    HdrReason reason{HdrReason::OutputNotQueried};
    bool peak_from_display{false};
    OutputSettings settings{}; // valid() for HDR10; untouched defaults for SDR
};

// Lowest peak a display may report and still be believed. DisplayHDR 400 is
// the lowest VESA HDR tier; anything below 100 nits is not an HDR panel.
inline constexpr float kMinPlausiblePeakNits = 100.f;
inline constexpr float kFallbackPeakNits = 400.f;

inline bool plausible_peak(float nits) noexcept {
    return std::isfinite(nits) && nits >= kMinPlausiblePeakNits && nits <= static_cast<float>(kPqMaxNits);
}

inline HdrDecision decide_output(const DisplayFacts& facts, const HdrPreferences& prefs) {
    HdrDecision d{};
    auto sdr = [&d](HdrReason r) {
        d.mode = OutputMode::Sdr;
        d.format = SwapFormat::Rgba8Unorm;
        d.color_space = OutputColorSpace::SdrG22P709;
        d.reason = r;
        d.peak_from_display = false;
        d.settings = OutputSettings{};
        return d;
    };
    if (!prefs.hdr_requested) return sdr(HdrReason::UserDisabled);
    if (!facts.output_queried) return sdr(HdrReason::OutputNotQueried);
    switch (facts.color_space) {
    case OutputColorSpace::Hdr10G2084P2020: break;
    case OutputColorSpace::SdrG22P709: return sdr(HdrReason::OutputInSdrMode);
    default: return sdr(HdrReason::OutputColorSpaceUnsupported);
    }
    if (!facts.swap_chain_queried) return sdr(HdrReason::SwapChainNotQueried);
    if (facts.swap_chain_format != SwapFormat::Rgb10A2Unorm) return sdr(HdrReason::SwapChain8Bit);
    if (!facts.swap_chain_pq_present) return sdr(HdrReason::SwapChainRefusesPq);

    OutputSettings s{};
    d.peak_from_display = plausible_peak(facts.max_luminance);
    s.display_peak_nits = d.peak_from_display ? facts.max_luminance : kFallbackPeakNits;
    // Paper white and HUD may not sit above the roll-off knee, or every
    // menu would be compressed; clamp them, keep the knee at its default.
    const float knee_nits = s.knee * s.display_peak_nits;
    auto level = [knee_nits](float v, float fallback) {
        if (!std::isfinite(v) || v <= 0.f) v = fallback;
        return v > knee_nits ? knee_nits : v;
    };
    s.paper_white_nits = level(prefs.paper_white_nits, 200.f);
    s.hud_nits = level(prefs.hud_nits, s.paper_white_nits);
    if (!valid(s)) return sdr(HdrReason::OutputColorSpaceUnsupported); // unreachable by construction
    d.mode = OutputMode::Hdr10;
    d.format = SwapFormat::Rgb10A2Unorm;
    d.color_space = OutputColorSpace::Hdr10G2084P2020;
    d.reason = d.peak_from_display ? HdrReason::Hdr10Active : HdrReason::Hdr10FallbackPeak;
    d.settings = s;
    return d;
}

inline const wchar_t* reason_text(HdrReason r) noexcept {
    switch (r) {
    case HdrReason::Hdr10Active: return L"HDR10 (PQ, Rec.2020)";
    case HdrReason::UserDisabled: return L"off (not requested)";
    case HdrReason::OutputNotQueried: return L"off (display not queried)";
    case HdrReason::OutputInSdrMode: return L"off (display is in SDR mode)";
    case HdrReason::OutputColorSpaceUnsupported: return L"off (display colour space not HDR10)";
    case HdrReason::SwapChainNotQueried: return L"off (swap chain not queried)";
    case HdrReason::SwapChain8Bit: return L"off (8-bit swap chain; no 10-bit output path yet)";
    case HdrReason::SwapChainRefusesPq: return L"off (swap chain refuses PQ)";
    case HdrReason::Hdr10FallbackPeak: return L"HDR10 (display peak not reported, using 400 nits)";
    }
    return L"off";
}

inline std::wstring status_text(const HdrDecision& d) {
    std::wstring t = L"HDR: ";
    t += reason_text(d.reason);
    if (d.mode == OutputMode::Hdr10 && d.peak_from_display)
        t += L", peak " + std::to_wstring(static_cast<int>(std::lround(d.settings.display_peak_nits))) + L" nits";
    return t;
}

} // namespace mtb::hdr
