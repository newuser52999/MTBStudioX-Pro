// HDR output decision from queried display facts (hdr_display_policy.hpp).
#include "../Source/Core/hdr_display_policy.hpp"

#include <cmath>
#include <cstdio>
#include <limits>

namespace {
int checks = 0, failures = 0;
void check(bool ok, const char* what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}
using namespace mtb::hdr;

DisplayFacts hdr_display(float peak) {
    DisplayFacts f;
    f.output_queried = true;
    f.color_space = OutputColorSpace::Hdr10G2084P2020;
    f.max_luminance = peak;
    f.min_luminance = 0.05f;
    f.max_full_frame_luminance = peak * 0.5f;
    f.swap_chain_queried = true;
    f.swap_chain_pq_present = true;
    f.swap_chain_format = SwapFormat::Rgb10A2Unorm;
    return f;
}
HdrPreferences on() {
    HdrPreferences p;
    p.hdr_requested = true;
    return p;
}
bool is_sdr(const HdrDecision& d, HdrReason r) {
    return d.mode == OutputMode::Sdr && d.format == SwapFormat::Rgba8Unorm &&
           d.color_space == OutputColorSpace::SdrG22P709 && d.reason == r && !d.peak_from_display;
}
} // namespace

int main() {
    // 1. All facts present: HDR10 with the display's own peak.
    {
        const auto d = decide_output(hdr_display(1000.f), on());
        check(d.mode == OutputMode::Hdr10, "hdr10 mode");
        check(d.format == SwapFormat::Rgb10A2Unorm, "10-bit format");
        check(d.color_space == OutputColorSpace::Hdr10G2084P2020, "pq colour space");
        check(d.reason == HdrReason::Hdr10Active, "active reason");
        check(d.peak_from_display && d.settings.display_peak_nits == 1000.f, "peak from display");
        check(valid(d.settings), "settings valid");
        check(status_text(d) == L"HDR: HDR10 (PQ, Rec.2020), peak 1000 nits", "status text");
    }
    // 2. Each missing fact keeps SDR, with its own reason, in order.
    {
        auto f = hdr_display(1000.f);
        check(is_sdr(decide_output(f, HdrPreferences{}), HdrReason::UserDisabled), "user off");
        auto g = f; g.output_queried = false;
        check(is_sdr(decide_output(g, on()), HdrReason::OutputNotQueried), "output not queried");
        g = f; g.color_space = OutputColorSpace::SdrG22P709;
        check(is_sdr(decide_output(g, on()), HdrReason::OutputInSdrMode), "windows hdr off");
        g = f; g.color_space = OutputColorSpace::Other;
        check(is_sdr(decide_output(g, on()), HdrReason::OutputColorSpaceUnsupported), "other colour space");
        g = f; g.color_space = OutputColorSpace::Unknown;
        check(is_sdr(decide_output(g, on()), HdrReason::OutputColorSpaceUnsupported), "unknown colour space");
        g = f; g.swap_chain_queried = false;
        check(is_sdr(decide_output(g, on()), HdrReason::SwapChainNotQueried), "swap chain not queried");
        g = f; g.swap_chain_format = SwapFormat::Rgba8Unorm;
        check(is_sdr(decide_output(g, on()), HdrReason::SwapChain8Bit), "8-bit chain");
        g = f; g.swap_chain_pq_present = false;
        check(is_sdr(decide_output(g, on()), HdrReason::SwapChainRefusesPq), "swap chain refuses");
        // A default-constructed fact set (nothing queried) is never HDR.
        check(is_sdr(decide_output(DisplayFacts{}, on()), HdrReason::OutputNotQueried), "nothing queried");
        check(status_text(decide_output(g, on())) == L"HDR: off (swap chain refuses PQ)", "sdr status text");
    }
    // 3. Implausible peaks fall back to 400 nits and say so; never shown as the display's.
    {
        const float bad[] = {0.f, -5.f, 99.9f, 10000.5f, 1e6f,
                             std::numeric_limits<float>::quiet_NaN(),
                             std::numeric_limits<float>::infinity()};
        for (float p : bad) {
            const auto d = decide_output(hdr_display(p), on());
            check(d.mode == OutputMode::Hdr10 && d.reason == HdrReason::Hdr10FallbackPeak, "fallback mode");
            check(!d.peak_from_display && d.settings.display_peak_nits == kFallbackPeakNits, "fallback peak");
            check(valid(d.settings), "fallback valid");
            check(status_text(d).find(L"peak not reported") != std::wstring::npos, "fallback text");
        }
        // Boundaries are believed.
        check(decide_output(hdr_display(100.f), on()).peak_from_display, "100 nits believed");
        check(decide_output(hdr_display(10000.f), on()).peak_from_display, "10000 nits believed");
    }
    // 4. Paper white and HUD never sit above the roll-off knee.
    {
        HdrPreferences p = on();
        p.paper_white_nits = 800.f;
        p.hud_nits = 900.f;
        const auto d = decide_output(hdr_display(400.f), p);
        const float knee = d.settings.knee * 400.f;
        check(d.settings.paper_white_nits == knee && d.settings.hud_nits == knee, "clamped to knee");
        p.paper_white_nits = std::numeric_limits<float>::quiet_NaN();
        p.hud_nits = -1.f;
        const auto e = decide_output(hdr_display(1000.f), p);
        check(e.settings.paper_white_nits == 200.f && e.settings.hud_nits == 200.f, "bad levels -> defaults");
        check(valid(e.settings), "defaults valid");
        p.paper_white_nits = 250.f;
        p.hud_nits = 150.f;
        const auto g = decide_output(hdr_display(1000.f), p);
        check(g.settings.paper_white_nits == 250.f && g.settings.hud_nits == 150.f, "plain levels kept");
    }
    // 5. The decision feeds hdr_output.hpp: a mid-grey scene pixel encodes below the peak.
    {
        const auto d = decide_output(hdr_display(600.f), on());
        const double white_pq = pq_encode(d.settings.paper_white_nits);
        check(white_pq > 0.0 && white_pq < pq_encode(600.0), "paper white below peak in PQ");
    }
    std::printf("hdr_display_policy_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
