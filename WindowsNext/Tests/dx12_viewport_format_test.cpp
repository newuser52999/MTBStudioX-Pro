// Back-buffer format of the preview viewport and the pipelines that draw into
// it, on WARP with the D3D12 debug layer when it is installed. Checks that a
// 10-bit (R10G10B10A2_UNORM) chain is created, keeps its format through a
// resize, is what the HDR probe records, and that a sprite pipeline is only
// used with a viewport of its own format. WARP/CI only: no AMD hardware and
// no HDR display, and nothing here switches the colour space to PQ.
#include "../Source/Core/dx12_character_preview.hpp"
#include "../Source/Core/dx12_hdr_output_probe.hpp"
#include <cstdio>

using Microsoft::WRL::ComPtr;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
HWND make_window(const wchar_t* title) {
    return CreateWindowW(L"MtbViewportFormatTest", title, WS_OVERLAPPEDWINDOW, 0, 0, 96, 64, nullptr, nullptr,
                         GetModuleHandleW(nullptr), nullptr);
}
DXGI_FORMAT chain_format(const mtb::Dx12Viewport& v) {
    DXGI_SWAP_CHAIN_DESC1 desc{};
    return v.swap_chain() && SUCCEEDED(v.swap_chain()->GetDesc1(&desc)) ? desc.Format : DXGI_FORMAT_UNKNOWN;
}
mtb::RgbaImage solid(unsigned w, unsigned h) {
    mtb::RgbaImage img;
    img.width = w; img.height = h;
    img.pixels.assign(std::size_t(w) * h * 4, 200);
    return img;
}
UINT64 debug_errors(ID3D12Device* device) {
    ComPtr<ID3D12InfoQueue> q;
    if (!device || FAILED(device->QueryInterface(IID_PPV_ARGS(q.GetAddressOf())))) return 0;
    UINT64 errors = 0;
    for (UINT64 i = 0, n = q->GetNumStoredMessages(); i < n; ++i) {
        SIZE_T size = 0;
        if (FAILED(q->GetMessage(i, nullptr, &size)) || !size) continue;
        std::vector<char> raw(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(raw.data());
        if (SUCCEEDED(q->GetMessage(i, m, &size)) &&
            (m->Severity == D3D12_MESSAGE_SEVERITY_ERROR || m->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION)) {
            ++errors;
            std::printf("debug layer: %.*s\n", int(m->DescriptionByteLength), m->pDescription);
        }
    }
    return errors;
}
} // namespace

int main() {
    bool debug_layer = false;
    {
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(debug.GetAddressOf())))) {
            debug->EnableDebugLayer();
            debug_layer = true;
        }
    }
    mtb::Dx12Device d;
    if (!d.start_warp()) { std::printf("SKIP: no WARP device\n"); return 77; }
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"MtbViewportFormatTest";
    RegisterClassW(&wc);

    // 1. Only the two presentable formats are accepted; a refused start leaves nothing behind.
    HWND w0 = make_window(L"refused");
    REQUIRE(w0 != nullptr, 1);
    {
        mtb::Dx12Viewport v;
        REQUIRE(!v.start(d, w0, 96, 64, DXGI_FORMAT_R16G16B16A16_FLOAT), 2);
        REQUIRE(!v.start(d, w0, 96, 64, DXGI_FORMAT_B8G8R8A8_UNORM), 3);
        REQUIRE(!v.active() && v.format() == DXGI_FORMAT_UNKNOWN, 4);
    }

    // 2. The default is the 8-bit SDR chain the app has always used.
    {
        mtb::Dx12Viewport v;
        REQUIRE(v.start(d, w0, 96, 64), 5);
        REQUIRE(v.format() == DXGI_FORMAT_R8G8B8A8_UNORM && chain_format(v) == DXGI_FORMAT_R8G8B8A8_UNORM, 6);
        REQUIRE(v.clear_frame(d, false), 7);
        v.stop();
        REQUIRE(v.format() == DXGI_FORMAT_UNKNOWN, 8);
    }
    DestroyWindow(w0);

    // 3. 10-bit chain: real format, kept through a resize, recorded by the HDR probe.
    HWND w10 = make_window(L"10-bit");
    REQUIRE(w10 != nullptr, 9);
    mtb::Dx12Viewport v10;
    REQUIRE(v10.start(d, w10, 96, 64, DXGI_FORMAT_R10G10B10A2_UNORM), 10);
    REQUIRE(v10.format() == DXGI_FORMAT_R10G10B10A2_UNORM && chain_format(v10) == DXGI_FORMAT_R10G10B10A2_UNORM, 11);
    REQUIRE(v10.clear_frame(d, true), 12);
    REQUIRE(v10.resize(d, 128, 80), 13);
    REQUIRE(chain_format(v10) == DXGI_FORMAT_R10G10B10A2_UNORM && v10.format() == DXGI_FORMAT_R10G10B10A2_UNORM, 14);
    {
        const auto facts = mtb::hdr::query_display_facts(w10, v10.swap_chain());
        REQUIRE(facts.swap_chain_queried && facts.swap_chain_format == mtb::hdr::SwapFormat::Rgb10A2Unorm, 15);
        mtb::hdr::HdrPreferences want; want.hdr_requested = true;
        const auto decision = mtb::hdr::decide_output(facts, want);
        std::printf("10-bit viewport: %ls\n", mtb::hdr::status_text(decision).c_str());
        // The SDR colour space on a 10-bit chain is never applied by the probe
        // (its format is the 8-bit one); HDR10 only where the output is in HDR mode.
        REQUIRE(decision.mode == mtb::hdr::OutputMode::Sdr ||
                    facts.color_space == mtb::hdr::OutputColorSpace::Hdr10G2084P2020, 16);
    }

    // 4. Sprites draw into the 10-bit chain through a pipeline built for it.
    mtb::sprites::CharacterPreview p10;
    REQUIRE(!p10.start(d, 4, DXGI_FORMAT_R16G16B16A16_FLOAT), 17);
    REQUIRE(p10.start(d, 4, v10.format()), 18);
    REQUIRE(p10.add_texture(v10, d, 7, solid(8, 8)), 19);
    std::vector<mtb::sprites::RenderSprite> sprites{
        {{7, {10, 10, 32, 32}, {0, 0, 8, 8, 1, 0}}, 7, 0, 0, 1, 1}};
    mtb::sprites::VertexBatch batch;
    mtb::sprites::Dx12SpriteBuffer buffer;
    REQUIRE(mtb::sprites::prepare_batch(mtb::sprites::build_quads(sprites, 128, 80), batch), 20);
    REQUIRE(mtb::sprites::upload_vertices(d.device(), batch, buffer), 21);

    // 5. An 8-bit pipeline is refused by the 10-bit viewport, and the viewport stays usable.
    mtb::sprites::Dx12SpritePipeline p8;
    REQUIRE(p8.start(d.device(), DXGI_FORMAT_R8G8B8A8_UNORM) && p8.format == DXGI_FORMAT_R8G8B8A8_UNORM, 22);
    mtb::sprites::Dx12SpritePipeline p10b;
    REQUIRE(p10b.start(d.device(), DXGI_FORMAT_R10G10B10A2_UNORM), 23);
    REQUIRE(!mtb::sprites::present_sprites(v10, d, p8, buffer, batch, {}, {}, false), 24);
    REQUIRE(v10.frame_ready(), 25);
    // An unbuilt pipeline is refused as well.
    REQUIRE(!mtb::sprites::present_sprites(v10, d, mtb::sprites::Dx12SpritePipeline{}, buffer, batch, {}, {}, false), 26);

    // 6. The 8-bit preview into an 8-bit viewport still works, and refuses the 10-bit one.
    HWND w8 = make_window(L"8-bit");
    REQUIRE(w8 != nullptr, 27);
    mtb::Dx12Viewport v8;
    REQUIRE(v8.start(d, w8, 96, 64), 28);
    mtb::sprites::CharacterPreview p8preview;
    REQUIRE(p8preview.start(d, 4), 29);
    REQUIRE(p8preview.add_texture(v8, d, 7, solid(8, 8)), 30);
    mtb::stage::Background background;
    mtb::scene2d::Scene scene;
    const std::vector<mtb::sprites::RenderSprite> overlay = sprites;
    REQUIRE(p8preview.stage_frame(v8, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, false, overlay), 31);
    REQUIRE(!p8preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 128, 80, false, overlay), 32);
    REQUIRE(p10.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 128, 80, false, overlay), 33);

    const UINT64 errors = debug_layer ? debug_errors(d.device()) : 0;
    std::printf("debug layer %s, %llu errors\n", debug_layer ? "on" : "not installed", errors);
    REQUIRE(errors == 0, 34);

    v8.stop();
    v10.stop();
    p8preview.reset_after_fence();
    p10.reset_after_fence();
    DestroyWindow(w8);
    DestroyWindow(w10);
    std::printf("dx12_viewport_format_test: ok (WARP/CI, not hardware)\n");
    return 0;
}
