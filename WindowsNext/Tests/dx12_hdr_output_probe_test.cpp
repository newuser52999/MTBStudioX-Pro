// HDR output probe against a real DXGI swap chain on WARP (CI runners have no
// GPU and no HDR display, so the expected decision there is SDR). This checks
// that the facts are real query results and that the colour space is only set
// when the chain's format and support agree. It says nothing about AMD
// hardware or any HDR monitor.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_hdr_output_probe.hpp"
#include <cstdio>

using Microsoft::WRL::ComPtr;
using namespace mtb::hdr;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
const char* name(OutputColorSpace c) {
    switch (c) {
    case OutputColorSpace::Unknown: return "unknown";
    case OutputColorSpace::SdrG22P709: return "G22_P709";
    case OutputColorSpace::Hdr10G2084P2020: return "G2084_P2020";
    default: return "other";
    }
}
ComPtr<IDXGISwapChain3> make_chain(mtb::Dx12Device& d, HWND w, DXGI_FORMAT format) {
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) return {};
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = 64; desc.Height = 64; desc.Format = format; desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> chain1;
    ComPtr<IDXGISwapChain3> chain3;
    if (FAILED(factory->CreateSwapChainForHwnd(d.queue(), w, &desc, nullptr, nullptr, chain1.GetAddressOf())) ||
        FAILED(chain1.As(&chain3)))
        return {};
    return chain3;
}
} // namespace

int main() {
    mtb::Dx12Device d;
    if (!d.start_warp()) { std::printf("SKIP: no WARP device\n"); return 77; }
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"MtbHdrProbeTest";
    RegisterClassW(&wc);
    HWND w = CreateWindowW(wc.lpszClassName, L"hdr probe", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr,
                           wc.hInstance, nullptr);
    REQUIRE(w != nullptr, 1);

    // 1. No chain, no window: nothing queried, SDR.
    {
        const auto f = query_display_facts(nullptr, nullptr);
        REQUIRE(!f.output_queried && !f.swap_chain_queried, 2);
        HdrPreferences p; p.hdr_requested = true;
        REQUIRE(decide_output(f, p).mode == OutputMode::Sdr, 3);
    }

    // 2. 10-bit chain: the chain answers the PQ question and its format is recorded.
    auto chain10 = make_chain(d, w, DXGI_FORMAT_R10G10B10A2_UNORM);
    REQUIRE(chain10, 4);
    const auto f10 = query_display_facts(w, chain10.Get());
    REQUIRE(f10.swap_chain_queried, 5);
    REQUIRE(f10.swap_chain_format == SwapFormat::Rgb10A2Unorm, 6);
    std::printf("output queried %d, colour space %s, max %.1f, min %.4f, full-frame %.1f nits; "
                "10-bit chain PQ present %d\n",
                f10.output_queried, name(f10.color_space), f10.max_luminance, f10.min_luminance,
                f10.max_full_frame_luminance, f10.swap_chain_pq_present);
    HdrPreferences want; want.hdr_requested = true;
    const auto d10 = decide_output(f10, want);
    std::printf("decision: %ls\n", status_text(d10).c_str());
    // HDR10 only when the output itself reports HDR mode.
    REQUIRE(d10.mode == OutputMode::Sdr || f10.color_space == OutputColorSpace::Hdr10G2084P2020, 7);

    // 3. The colour space is only set when the decision's format matches the chain.
    {
        HdrDecision sdr = decide_output(f10, HdrPreferences{});
        REQUIRE(sdr.mode == OutputMode::Sdr, 8);
        REQUIRE(!apply_color_space(chain10.Get(), sdr), 9); // SDR wants 8-bit; chain is 10-bit
        if (d10.mode == OutputMode::Hdr10) REQUIRE(apply_color_space(chain10.Get(), d10), 10);
    }

    // 4. 8-bit chain: SDR colour space applies; PQ support from it never enables HDR10.
    // A window holds one flip-model chain, so the 8-bit chain gets its own window.
    HWND w8 = CreateWindowW(wc.lpszClassName, L"hdr probe 8-bit", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr,
                            nullptr, wc.hInstance, nullptr);
    REQUIRE(w8 != nullptr, 16);
    auto chain8 = make_chain(d, w8, DXGI_FORMAT_R8G8B8A8_UNORM);
    chain10.Reset();
    REQUIRE(chain8, 11);
    const auto f8 = query_display_facts(w8, chain8.Get());
    REQUIRE(f8.swap_chain_queried && f8.swap_chain_format == SwapFormat::Rgba8Unorm, 12);
    const auto d8 = decide_output(f8, want);
    REQUIRE(d8.mode == OutputMode::Sdr, 13);
    REQUIRE(f8.color_space != OutputColorSpace::Hdr10G2084P2020 || d8.reason == HdrReason::SwapChain8Bit, 14);
    REQUIRE(apply_color_space(chain8.Get(), d8), 15);
    std::printf("8-bit chain decision: %ls\n", status_text(d8).c_str());

    chain8.Reset();
    DestroyWindow(w8);
    DestroyWindow(w);
    std::printf("dx12_hdr_output_probe_test: ok (WARP/CI, not hardware)\n");
    return 0;
}
