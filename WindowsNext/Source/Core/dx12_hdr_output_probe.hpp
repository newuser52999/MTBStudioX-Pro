#pragma once
// Windows half of the HDR output decision: fills hdr::DisplayFacts from the
// live output and swap chain. Every field is a query result; a failed query
// leaves its "not queried" default, which keeps the decision at SDR.
//
// Output: the DXGI output with the largest overlap with the window, across
// every adapter (what Microsoft's D3D12HDR sample does: GetContainingOutput
// can name a stale output after the window moves), read with
// IDXGIOutput6::GetDesc1 (colour space, MaxLuminance, MinLuminance,
// MaxFullFrameLuminance). Falls back to IDXGISwapChain::GetContainingOutput.
//
// Swap chain: CheckColorSpaceSupport(DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020),
// with the chain's real back-buffer format recorded, so support reported by
// an 8-bit chain is not mistaken for a working HDR10 path.

#include "hdr_display_policy.hpp"

#include <algorithm>

#include <windows.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

namespace mtb::hdr {

inline OutputColorSpace from_dxgi(DXGI_COLOR_SPACE_TYPE c) noexcept {
    switch (c) {
    case DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709: return OutputColorSpace::SdrG22P709;
    case DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020: return OutputColorSpace::Hdr10G2084P2020;
    default: return OutputColorSpace::Other;
    }
}

inline DXGI_COLOR_SPACE_TYPE to_dxgi(OutputColorSpace c) noexcept {
    return c == OutputColorSpace::Hdr10G2084P2020 ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
                                                  : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
}

inline DXGI_FORMAT to_dxgi(SwapFormat f) noexcept {
    return f == SwapFormat::Rgb10A2Unorm ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
}

namespace detail {
inline long overlap(const RECT& a, const RECT& b) noexcept {
    const long w = (std::min)(a.right, b.right) - (std::max)(a.left, b.left);
    const long h = (std::min)(a.bottom, b.bottom) - (std::max)(a.top, b.top);
    return w > 0 && h > 0 ? w * h : 0;
}
inline bool read_desc1(IDXGIOutput* output, DisplayFacts& f) {
    Microsoft::WRL::ComPtr<IDXGIOutput6> o6;
    DXGI_OUTPUT_DESC1 d{};
    if (!output || FAILED(output->QueryInterface(IID_PPV_ARGS(o6.GetAddressOf()))) || FAILED(o6->GetDesc1(&d)))
        return false;
    f.output_queried = true;
    f.color_space = from_dxgi(d.ColorSpace);
    f.max_luminance = d.MaxLuminance;
    f.min_luminance = d.MinLuminance;
    f.max_full_frame_luminance = d.MaxFullFrameLuminance;
    return true;
}
} // namespace detail

inline DisplayFacts query_display_facts(HWND window, IDXGISwapChain3* chain) {
    DisplayFacts f{};
    RECT win{};
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (window && GetWindowRect(window, &win) && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) {
        Microsoft::WRL::ComPtr<IDXGIOutput> best;
        long best_area = 0;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT a = 0; SUCCEEDED(factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf())); ++a) {
            Microsoft::WRL::ComPtr<IDXGIOutput> output;
            for (UINT o = 0; SUCCEEDED(adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf())); ++o) {
                DXGI_OUTPUT_DESC desc{};
                if (FAILED(output->GetDesc(&desc))) continue;
                const long area = detail::overlap(win, desc.DesktopCoordinates);
                if (area > best_area) {
                    best_area = area;
                    best = output;
                }
            }
        }
        if (best) detail::read_desc1(best.Get(), f);
    }
    if (!f.output_queried && chain) {
        Microsoft::WRL::ComPtr<IDXGIOutput> output;
        if (SUCCEEDED(chain->GetContainingOutput(output.GetAddressOf()))) detail::read_desc1(output.Get(), f);
    }
    if (chain) {
        DXGI_SWAP_CHAIN_DESC1 desc{};
        UINT support = 0;
        if (SUCCEEDED(chain->GetDesc1(&desc)) &&
            SUCCEEDED(chain->CheckColorSpaceSupport(DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020, &support))) {
            f.swap_chain_queried = true;
            f.swap_chain_pq_present = (support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT) != 0;
            f.swap_chain_format =
                desc.Format == DXGI_FORMAT_R10G10B10A2_UNORM ? SwapFormat::Rgb10A2Unorm : SwapFormat::Rgba8Unorm;
        }
    }
    return f;
}

// Sets the chain's colour space to the decision's, after asking the chain it
// can present it. The chain's format must already be the decision's format.
inline bool apply_color_space(IDXGISwapChain3* chain, const HdrDecision& d) {
    if (!chain) return false;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    if (FAILED(chain->GetDesc1(&desc)) || desc.Format != to_dxgi(d.format)) return false;
    const DXGI_COLOR_SPACE_TYPE cs = to_dxgi(d.color_space);
    UINT support = 0;
    if (FAILED(chain->CheckColorSpaceSupport(cs, &support)) ||
        !(support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))
        return false;
    return SUCCEEDED(chain->SetColorSpace1(cs));
}

} // namespace mtb::hdr
