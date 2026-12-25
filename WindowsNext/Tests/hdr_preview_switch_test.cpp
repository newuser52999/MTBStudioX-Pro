// Behaviour of Core/hdr_preview_switch.hpp: the opt-in HDR10 preview steps
// (8-bit -> 10-bit probe -> HDR10, or back to 8-bit) from queried facts only.
// Portable; no GPU, no display. Fails on a switch that rebuilds in a loop,
// starts HDR10 without the 10-bit chain's PQ support, or ignores the opt-in.
#include "../Source/Core/hdr_preview_switch.hpp"

#include <cmath>
#include <cstdio>
#include <limits>

using namespace mtb::hdr;

static int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static DisplayFacts display(OutputColorSpace cs, float peak = 800.f) {
    DisplayFacts f{};
    f.output_queried = true;
    f.color_space = cs;
    f.max_luminance = peak;
    f.min_luminance = 0.05f;
    f.max_full_frame_luminance = peak / 2;
    return f;
}
static DisplayFacts chain8(DisplayFacts f) {
    f.swap_chain_queried = true;
    f.swap_chain_format = SwapFormat::Rgba8Unorm;
    f.swap_chain_pq_present = true; // an 8-bit chain may say so; it does not count
    return f;
}
static DisplayFacts chain10(DisplayFacts f, bool pq = true) {
    f.swap_chain_queried = true;
    f.swap_chain_format = SwapFormat::Rgb10A2Unorm;
    f.swap_chain_pq_present = pq;
    return f;
}

int main() {
    const auto hdr_display = display(OutputColorSpace::Hdr10G2084P2020);
    const auto sdr_display = display(OutputColorSpace::SdrG22P709);

    // 1. Not opted in: the 8-bit chain stays, whatever the display; a 10-bit one goes back.
    {
        HdrPreviewSwitch s;
        auto r = s.next(false, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::KeepSdr);
        CHECK(r.reason == L"HDR: off (not requested)");
        r = s.next(false, PreviewChain::Probe10Bit, chain10(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild8Bit);
        r = s.next(false, PreviewChain::Hdr10, chain10(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild8Bit);
        CHECK(r.decision.mode == OutputMode::Sdr);
    }

    // 2. Opted in, display in SDR mode or unknown: no rebuild, a reason instead.
    {
        HdrPreviewSwitch s;
        auto r = s.next(true, PreviewChain::Sdr8Bit, chain8(sdr_display));
        CHECK(r.step == PreviewStep::KeepSdr && r.reason == L"HDR: off (display is in SDR mode)");
        DisplayFacts none{};
        r = s.next(true, PreviewChain::Sdr8Bit, none);
        CHECK(r.step == PreviewStep::KeepSdr && r.reason == L"HDR: off (display not queried)");
        r = s.next(true, PreviewChain::Sdr8Bit, chain8(display(OutputColorSpace::Other)));
        CHECK(r.step == PreviewStep::KeepSdr && r.reason == L"HDR: off (display colour space not HDR10)");
        r = s.next(true, PreviewChain::Sdr8Bit, chain8(display(OutputColorSpace::Unknown)));
        CHECK(r.step == PreviewStep::KeepSdr);
    }

    // 3. Opted in, HDR display: 8-bit -> probe 10-bit -> HDR10 with the display's peak.
    {
        HdrPreviewSwitch s;
        auto r = s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild10Bit);
        CHECK(r.decision.mode == OutputMode::Sdr); // nothing decided from an 8-bit chain
        r = s.next(true, PreviewChain::Probe10Bit, chain10(hdr_display));
        CHECK(r.step == PreviewStep::StartHdr10);
        CHECK(r.decision.mode == OutputMode::Hdr10 && r.decision.format == SwapFormat::Rgb10A2Unorm);
        CHECK(r.decision.settings.display_peak_nits == 800.f && valid(r.decision.settings));
        CHECK(r.reason == L"HDR: HDR10 (PQ, Rec.2020), peak 800 nits");
        s.started_hdr(r.decision.settings);
        r = s.next(true, PreviewChain::Hdr10, chain10(hdr_display));
        CHECK(r.step == PreviewStep::KeepHdr10);
        // Paper white changed by the user: update, no rebuild.
        HdrPreferences brighter; brighter.paper_white_nits = 300.f; brighter.hud_nits = 250.f;
        r = s.next(true, PreviewChain::Hdr10, chain10(hdr_display), brighter);
        CHECK(r.step == PreviewStep::UpdateHdr10 && r.decision.settings.paper_white_nits == 300.f);
        s.started_hdr(r.decision.settings);
        r = s.next(true, PreviewChain::Hdr10, chain10(hdr_display), brighter);
        CHECK(r.step == PreviewStep::KeepHdr10);
        // The window moves to a brighter display: update with its peak.
        r = s.next(true, PreviewChain::Hdr10, chain10(display(OutputColorSpace::Hdr10G2084P2020, 1400.f)), brighter);
        CHECK(r.step == PreviewStep::UpdateHdr10 && r.decision.settings.display_peak_nits == 1400.f);
        s.started_hdr(r.decision.settings);
        // Windows HDR turned off: back to 8-bit, then stays there without a loop.
        r = s.next(true, PreviewChain::Hdr10, chain10(sdr_display));
        CHECK(r.step == PreviewStep::Rebuild8Bit && r.decision.mode == OutputMode::Sdr);
        r = s.next(true, PreviewChain::Sdr8Bit, chain8(sdr_display));
        CHECK(r.step == PreviewStep::KeepSdr);
        // Turned back on: the probe runs again.
        r = s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild10Bit);
    }

    // 4. The 10-bit chain refuses PQ: back to 8-bit once, then no rebuild loop
    //    for the same display; the refusal is the status reason.
    {
        HdrPreviewSwitch s;
        auto r = s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild10Bit);
        r = s.next(true, PreviewChain::Probe10Bit, chain10(hdr_display, false));
        CHECK(r.step == PreviewStep::Rebuild8Bit && r.reason == L"HDR: off (swap chain refuses PQ)");
        CHECK(s.refused());
        for (int i = 0; i < 5; ++i) {
            r = s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
            CHECK(r.step == PreviewStep::KeepSdr && r.reason == L"HDR: off (swap chain refuses PQ)");
        }
        // Opt-in off and on again: one new attempt.
        r = s.next(false, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::KeepSdr && !s.refused());
        r = s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild10Bit);
        // A different display (other peak): a new attempt too.
        HdrPreviewSwitch t;
        (void)t.next(true, PreviewChain::Probe10Bit, chain10(hdr_display, false));
        r = t.next(true, PreviewChain::Sdr8Bit, chain8(display(OutputColorSpace::Hdr10G2084P2020, 600.f)));
        CHECK(r.step == PreviewStep::Rebuild10Bit);
    }

    // 5. apply_color_space or start_hdr failed: back to 8-bit and no retry for the same facts.
    {
        HdrPreviewSwitch s;
        (void)s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        auto r = s.next(true, PreviewChain::Probe10Bit, chain10(hdr_display));
        CHECK(r.step == PreviewStep::StartHdr10);
        s.failed_hdr_start(L"colour space not applied");
        CHECK(s.refused());
        r = s.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::KeepSdr && r.reason == L"HDR: off (colour space not applied)");
        HdrPreviewSwitch u;
        u.failed_hdr_start(nullptr);
        (void)u; // a failure without a reason still says something
        r = u.next(true, PreviewChain::Sdr8Bit, chain8(hdr_display));
        CHECK(r.step == PreviewStep::Rebuild10Bit); // first facts seen: a fresh attempt
    }

    // 6. Implausible peak: HDR10 with the 400-nit fallback, and the reason says so.
    {
        HdrPreviewSwitch s;
        const auto odd = display(OutputColorSpace::Hdr10G2084P2020, std::numeric_limits<float>::quiet_NaN());
        auto r = s.next(true, PreviewChain::Sdr8Bit, chain8(odd));
        CHECK(r.step == PreviewStep::Rebuild10Bit);
        r = s.next(true, PreviewChain::Probe10Bit, chain10(odd));
        CHECK(r.step == PreviewStep::StartHdr10 && r.decision.settings.display_peak_nits == kFallbackPeakNits);
        CHECK(r.reason == L"HDR: HDR10 (display peak not reported, using 400 nits)");
        s.started_hdr(r.decision.settings);
        // NaN facts compare equal to themselves: no spurious update every frame.
        r = s.next(true, PreviewChain::Hdr10, chain10(odd));
        CHECK(r.step == PreviewStep::KeepHdr10);
        // ... and a refusal on such a display is not retried in a loop.
        HdrPreviewSwitch t;
        (void)t.next(true, PreviewChain::Probe10Bit, chain10(odd, false));
        for (int i = 0; i < 3; ++i) {
            r = t.next(true, PreviewChain::Sdr8Bit, chain8(odd));
            CHECK(r.step == PreviewStep::KeepSdr);
        }
    }

    // 7. A 10-bit chain is never kept without HDR10, and HDR10 is never
    //    started from an 8-bit query, for every combination of facts.
    {
        const OutputColorSpace spaces[] = {OutputColorSpace::Unknown, OutputColorSpace::SdrG22P709,
                                           OutputColorSpace::Hdr10G2084P2020, OutputColorSpace::Other};
        const PreviewChain chains[] = {PreviewChain::Sdr8Bit, PreviewChain::Probe10Bit, PreviewChain::Hdr10};
        for (int opt = 0; opt < 2; ++opt)
            for (auto cs : spaces)
                for (int queried = 0; queried < 2; ++queried)
                    for (int pq = 0; pq < 2; ++pq)
                        for (auto chain : chains) {
                            HdrPreviewSwitch s;
                            auto f = display(cs);
                            f.output_queried = queried != 0;
                            f = chain == PreviewChain::Sdr8Bit ? chain8(f) : chain10(f, pq != 0);
                            const auto r = s.next(opt != 0, chain, f);
                            const bool hdr_step = r.step == PreviewStep::StartHdr10 ||
                                                  r.step == PreviewStep::KeepHdr10 ||
                                                  r.step == PreviewStep::UpdateHdr10;
                            if (chain == PreviewChain::Sdr8Bit) CHECK(!hdr_step && r.step != PreviewStep::Rebuild8Bit);
                            if (hdr_step) {
                                CHECK(opt && queried && pq && cs == OutputColorSpace::Hdr10G2084P2020);
                                CHECK(valid(r.decision.settings));
                            }
                            if (chain != PreviewChain::Sdr8Bit && !hdr_step) CHECK(r.step == PreviewStep::Rebuild8Bit);
                            if (r.step == PreviewStep::Rebuild10Bit)
                                CHECK(opt && queried && cs == OutputColorSpace::Hdr10G2084P2020);
                            CHECK(!r.reason.empty());
                        }
    }

    std::printf("hdr_preview_switch_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
