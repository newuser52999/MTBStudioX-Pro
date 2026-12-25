#pragma once
// What the stage and character preview should do about HDR10 next, from the
// user's explicit opt-in and the facts queried from the display and the
// preview's current swap chain (Core/dx12_hdr_output_probe.hpp). Portable and
// side-effect free: the app carries the step out (rebuild the viewport, start
// CharacterPreview in SDR or HDR mode, hdr::apply_color_space).
//
// The order matters because PQ support can only be asked of a 10-bit chain:
//  1. Opt-in off: an 8-bit chain stays; a 10-bit one goes back to 8-bit.
//  2. Opt-in on, 8-bit chain: rebuild as 10-bit only when the display itself
//     is in HDR mode (Windows HDR on). Otherwise stay 8-bit and say why;
//     rebuilding would only ask a question whose answer is already no.
//  3. Opt-in on, 10-bit chain: hdr::decide_output. HDR10 means start the
//     HDR preview and apply the PQ colour space; anything else goes back to
//     8-bit, once, and is not retried until the facts or the opt-in change
//     (no rebuild loop while the display stays SDR).
// A failed apply_color_space or HDR start is reported with failed_hdr_start:
// the chain goes back to 8-bit and the attempt is not repeated for the same
// facts. Nothing here claims HDR output on hardware; CI runs on WARP without
// an HDR display.

#include "hdr_display_policy.hpp"

#include <cstdint>
#include <string>

namespace mtb::hdr {

enum class PreviewStep : std::uint8_t {
    KeepSdr,          // 8-bit chain, SDR preview: nothing to do
    Rebuild10Bit,     // stop the preview, start a 10-bit chain, query again
    StartHdr10,       // 10-bit chain says HDR10: apply_color_space, start_hdr
    KeepHdr10,        // already presenting HDR10 with these settings
    UpdateHdr10,      // HDR10 stays, settings changed (set_hdr_settings)
    Rebuild8Bit,      // back to the 8-bit chain and the SDR preview
};

enum class PreviewChain : std::uint8_t { Sdr8Bit, Probe10Bit, Hdr10 };

struct PreviewSwitchResult {
    PreviewStep step{PreviewStep::KeepSdr};
    HdrDecision decision{};  // valid settings when step is StartHdr10, KeepHdr10 or UpdateHdr10
    std::wstring reason;     // for the status line
};

class HdrPreviewSwitch {
public:
    // chain: what the preview currently presents through. facts: queried
    // from that chain and its window's output this time.
    PreviewSwitchResult next(bool opted_in, PreviewChain chain, const DisplayFacts& facts,
                             const HdrPreferences& prefs = {}) {
        HdrPreferences p = prefs;
        p.hdr_requested = opted_in;
        PreviewSwitchResult r{};
        const bool facts_changed = !have_last_ || !same(facts, last_) || opted_in != last_opt_in_;
        if (facts_changed) refused_ = false;
        have_last_ = true;
        last_ = facts;
        last_opt_in_ = opted_in;

        if (!opted_in) {
            r.decision = decide_output(facts, p);
            r.reason = status_text(r.decision);
            r.step = chain == PreviewChain::Sdr8Bit ? PreviewStep::KeepSdr : PreviewStep::Rebuild8Bit;
            return r;
        }
        if (chain == PreviewChain::Sdr8Bit) {
            if (refused_) {
                r.reason = refusal_;
                r.step = PreviewStep::KeepSdr;
                return r;
            }
            if (!facts.output_queried) return sdr(r, L"HDR: off (display not queried)");
            if (facts.color_space == OutputColorSpace::SdrG22P709) return sdr(r, L"HDR: off (display is in SDR mode)");
            if (facts.color_space != OutputColorSpace::Hdr10G2084P2020)
                return sdr(r, L"HDR: off (display colour space not HDR10)");
            r.step = PreviewStep::Rebuild10Bit;
            r.reason = L"HDR: checking the 10-bit swap chain";
            return r;
        }
        r.decision = decide_output(facts, p);
        r.reason = status_text(r.decision);
        if (r.decision.mode != OutputMode::Hdr10) {
            // Remember the answer so the 8-bit chain does not rebuild again for the same facts.
            refused_ = true;
            refusal_ = r.reason;
            r.step = PreviewStep::Rebuild8Bit;
            return r;
        }
        if (chain == PreviewChain::Probe10Bit) {
            r.step = PreviewStep::StartHdr10;
        } else {
            r.step = same(r.decision.settings, applied_) ? PreviewStep::KeepHdr10 : PreviewStep::UpdateHdr10;
        }
        return r;
    }

    // The app reports what it did with StartHdr10 / UpdateHdr10.
    void started_hdr(const OutputSettings& s) { applied_ = s; }
    // apply_color_space or start_hdr failed: back to 8-bit and do not try
    // again until the facts or the opt-in change.
    void failed_hdr_start(const wchar_t* why) {
        refused_ = true;
        refusal_ = std::wstring(L"HDR: off (") + (why && *why ? why : L"HDR10 start failed") + L")";
    }
    bool refused() const noexcept { return refused_; }

private:
    static PreviewSwitchResult& sdr(PreviewSwitchResult& r, const wchar_t* why) {
        r.step = PreviewStep::KeepSdr;
        r.reason = why;
        return r;
    }
    static bool same_float(float a, float b) noexcept { return a == b || (a != a && b != b); }
    static bool same(const OutputSettings& a, const OutputSettings& b) noexcept {
        return same_float(a.paper_white_nits, b.paper_white_nits) && same_float(a.hud_nits, b.hud_nits) &&
               same_float(a.display_peak_nits, b.display_peak_nits) && same_float(a.knee, b.knee);
    }
    // The swap-chain fields differ between an 8-bit and a 10-bit query by
    // design, so only the display's own facts decide whether to retry.
    static bool same(const DisplayFacts& a, const DisplayFacts& b) noexcept {
        return a.output_queried == b.output_queried && a.color_space == b.color_space &&
               same_float(a.max_luminance, b.max_luminance) && same_float(a.min_luminance, b.min_luminance) &&
               same_float(a.max_full_frame_luminance, b.max_full_frame_luminance);
    }

    bool have_last_ = false;
    DisplayFacts last_{};
    bool last_opt_in_ = false;
    bool refused_ = false;
    std::wstring refusal_;
    OutputSettings applied_{0.f, 0.f, 0.f, 0.f}; // invalid: nothing applied yet
};

} // namespace mtb::hdr
