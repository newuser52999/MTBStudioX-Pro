#pragma once
#include "dx12_character_preview.hpp"
#include "dx12_hdr_output_probe.hpp"
#include "hdr_preview_switch.hpp"

namespace mtb::hdr {
// Call between synchronous viewport frames, before recording any new uploads.
class PreviewOutput {
    HdrPreviewSwitch policy_;
    ULONGLONG next_probe_ = 0;
    bool requested_ = false;
    std::wstring status_;
public:
    const std::wstring& status() const { return status_; }
    void invalidate() { next_probe_ = 0; }
    bool update(HWND window, Dx12Viewport& view, Dx12Device& device,
                sprites::CharacterPreview& preview, bool requested, UINT width, UINT height) {
        if (!window || !width || !height || !device.active() || !view.frame_ready()) return false;
        const auto now = GetTickCount64();
        const auto ten = Dx12HdrEncodePass::kOutputFormat;
        const auto eight = DXGI_FORMAT_R8G8B8A8_UNORM;
        const bool has_ten = view.format() == ten;
        if (!requested && !has_ten && !preview.hdr()) {
            if (requested_) policy_ = {};
            requested_ = false;
            status_ = L"HDR: off";
            return true;
        }
        if (requested && requested_ && now < next_probe_ && has_ten == preview.hdr()) return true;
        requested_ = requested;
        next_probe_ = now + 1000;
        if (view.last_signal() != view.completed_signal()) return false;
        auto decide = [&](PreviewChain chain) {
            return policy_.next(requested, chain, query_display_facts(window, view.swap_chain()));
        };
        auto step = decide(has_ten ? (preview.hdr() ? PreviewChain::Hdr10 : PreviewChain::Probe10Bit)
                                   : PreviewChain::Sdr8Bit);
        status_ = step.reason;
        if (step.step == PreviewStep::KeepSdr || step.step == PreviewStep::KeepHdr10) return true;
        if (step.step == PreviewStep::UpdateHdr10 && preview.set_hdr_settings(step.decision.settings)) {
            policy_.started_hdr(step.decision.settings);
            return true;
        }
        if (step.step == PreviewStep::Rebuild10Bit) {
            view.stop();
            if (view.start(device, window, width, height, ten)) {
                step = decide(PreviewChain::Probe10Bit);
                status_ = step.reason;
            } else {
                policy_.failed_hdr_start(L"10-bit swap chain unavailable");
                status_ = L"HDR: 10-bit swap chain unavailable";
            }
        }
        if (step.step == PreviewStep::StartHdr10) {
            if (apply_color_space(view.swap_chain(), step.decision) &&
                preview.change_output_after_fence(device, width, height, &step.decision.settings)) {
                policy_.started_hdr(step.decision.settings);
                return true;
            }
            policy_.failed_hdr_start(L"PQ or scene allocation failed");
            status_ = L"HDR: PQ or scene allocation failed";
        }
        view.stop();
        return view.start(device, window, width, height, eight) &&
               (!preview.hdr() || preview.change_output_after_fence(device, width, height, nullptr));
    }
};
}
