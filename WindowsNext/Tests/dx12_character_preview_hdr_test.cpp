// CharacterPreview in HDR mode (Core/dx12_character_preview.hpp, start_hdr),
// on WARP with the D3D12 debug layer when it is installed:
//  - start_hdr builds the RGBA16F sprite pipeline and the scene frame, and
//    refuses invalid output settings, a second start and an inactive device;
//  - stage frames (with and without sprites) and character frames present
//    into a 10-bit viewport through the scene frame and the HDR10 encode
//    pass, and the scene frame follows the back buffer after a resize;
//  - an 8-bit viewport is refused and stays usable; an SDR preview is refused
//    by the 10-bit viewport;
//  - set_hdr_settings takes valid settings only; reset_after_fence leaves an
//    SDR start possible on the same object.
// The pixel arithmetic of the path is checked in dx12_hdr_sprite_frame_test.
// WARP/CI only: not AMD hardware and no HDR display; the swap chain's colour
// space is not switched to PQ here (that is hdr::apply_color_space's, and only
// when the decision is HDR10).
#include "../Source/Core/dx12_preview_output.hpp"
#include "../Source/Core/dx12_hdr_output_probe.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

using Microsoft::WRL::ComPtr;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
HWND make_window(const wchar_t* title) {
    return CreateWindowW(L"MtbCharacterPreviewHdrTest", title, WS_OVERLAPPEDWINDOW, 0, 0, 96, 64, nullptr, nullptr,
                         GetModuleHandleW(nullptr), nullptr);
}
mtb::RgbaImage solid(unsigned w, unsigned h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    mtb::RgbaImage img;
    img.width = w; img.height = h;
    img.pixels.resize(std::size_t(w) * h * 4);
    for (std::size_t i = 0; i < img.pixels.size(); i += 4) {
        img.pixels[i] = r; img.pixels[i + 1] = g; img.pixels[i + 2] = b; img.pixels[i + 3] = a;
    }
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
    wc.lpszClassName = L"MtbCharacterPreviewHdrTest";
    RegisterClassW(&wc);

    const mtb::hdr::OutputSettings settings{200.f, 200.f, 1000.f, 0.75f};

    // 1. start_hdr: invalid settings and a stopped device are refused, nothing is left behind.
    {
        mtb::sprites::CharacterPreview p;
        mtb::hdr::OutputSettings bad = settings;
        bad.display_peak_nits = std::numeric_limits<float>::quiet_NaN();
        REQUIRE(!p.start_hdr(d, 96, 64, bad), 1);
        bad = settings; bad.knee = 1.0f;
        REQUIRE(!p.start_hdr(d, 96, 64, bad), 2);
        REQUIRE(!p.start_hdr(d, 0, 64, settings), 3);
        REQUIRE(!p.hdr(), 4);
        mtb::Dx12Device stopped;
        REQUIRE(!p.start_hdr(stopped, 96, 64, settings), 5);
        // After the refusals the same object still starts.
        REQUIRE(p.start_hdr(d, 96, 64, settings, 4) && p.hdr(), 6);
        REQUIRE(!p.start_hdr(d, 96, 64, settings) && !p.start(d, 4), 7);
        p.reset_after_fence();
        REQUIRE(!p.hdr(), 8);
    }

    // 2. A 10-bit viewport and an HDR preview drawing a stage overlay and characters.
    HWND w10 = make_window(L"10-bit");
    REQUIRE(w10 != nullptr, 10);
    mtb::Dx12Viewport v10;
    REQUIRE(v10.start(d, w10, 96, 64, DXGI_FORMAT_R10G10B10A2_UNORM), 11);
    mtb::sprites::CharacterPreview preview;
    REQUIRE(preview.start_hdr(d, 96, 64, settings, 8), 12);
    REQUIRE(preview.hdr() && preview.hdr_settings().display_peak_nits == 1000.f, 13);
    const auto before_upload = v10.swap_chain()->GetCurrentBackBufferIndex();
    REQUIRE(preview.add_texture(v10, d, 7, solid(8, 8, 200, 64, 16, 255)), 14);
    REQUIRE(v10.swap_chain()->GetCurrentBackBufferIndex() == before_upload, 106);
    REQUIRE(preview.add_texture(v10, d, 8, solid(4, 4, 255, 255, 255, 128)), 15);
    const std::vector<mtb::sprites::RenderSprite> overlay{
        {{7, {10, 10, 32, 32}, {0, 0, 8, 8, 1, 0}}, 7, 0, 0, 1, 1},
        {{8, {30, 20, 40, 30}, {0, 0, 4, 4, 1, 0}}, 8, 0, 0, 1, 1}};
    mtb::stage::Background background;
    mtb::scene2d::Scene scene;
    for (int i = 0; i < 3; ++i)
        REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, i == 0, overlay), 16 + i);
    // No sprites: the scene's background is encoded and presented.
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, false), 19);
    REQUIRE(preview.frame(v10, d, scene, {}, {}, 96, 64, false), 20);
    // A binding to a texture the cache does not hold is refused, the viewport stays usable.
    REQUIRE(!preview.frame(v10, d, scene, {}, {{99, 1, 8, 8}}, 96, 64, false), 21);
    REQUIRE(v10.frame_ready(), 22);
    const std::vector<mtb::sprites::RenderSprite> missing{{{99, {0, 0, 8, 8}, {0, 0, 8, 8, 1, 0}}, 99, 0, 0, 1, 1}};
    REQUIRE(!preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, false, missing), 23);
    REQUIRE(v10.frame_ready(), 24);

    REQUIRE(!preview.set_render_scale(0.f) && !preview.set_render_scale(1.1f), 101);
    REQUIRE(preview.set_render_scale(.5f), 102);
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, false, overlay), 103);
    REQUIRE(preview.render_width() == 48 && preview.render_height() == 32, 104);
    REQUIRE(preview.set_render_scale(1.f), 105);
    // 3. The scene frame follows the back buffer after a viewport resize.
    REQUIRE(v10.resize(d, 128, 80), 30);
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 128, 80, false, overlay), 31);
    REQUIRE(v10.resize(d, 64, 48), 32);
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 64, 48, false, overlay), 33);

    // 4. Settings: only valid ones are taken; frames continue with the new ones.
    {
        mtb::hdr::OutputSettings dim{100.f, 120.f, 400.f, 0.5f};
        REQUIRE(preview.set_hdr_settings(dim) && preview.hdr_settings().display_peak_nits == 400.f, 40);
        mtb::hdr::OutputSettings bad = dim; bad.paper_white_nits = -1.f;
        REQUIRE(!preview.set_hdr_settings(bad) && preview.hdr_settings().paper_white_nits == 100.f, 41);
        REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 64, 48, false, overlay), 42);
    }

    // 5. An 8-bit viewport is refused by the HDR preview and still presents its own frames.
    HWND w8 = make_window(L"8-bit");
    REQUIRE(w8 != nullptr, 50);
    mtb::Dx12Viewport v8;
    REQUIRE(v8.start(d, w8, 96, 64), 51);
    REQUIRE(!preview.stage_frame(v8, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, false, overlay), 52);
    REQUIRE(!preview.frame(v8, d, scene, {}, {}, 96, 64, false), 53);
    REQUIRE(v8.frame_ready() && v8.clear_frame(d, false), 54);

    // 6. An SDR preview is refused by the 10-bit viewport (its pipeline is not 10-bit),
    //    and is untouched by HDR mode: set_hdr_settings is refused there.
    {
        mtb::sprites::CharacterPreview sdr;
        REQUIRE(sdr.start(d, 4) && !sdr.hdr(), 60);
        REQUIRE(!sdr.set_hdr_settings(settings), 61);
        const auto sdr_buffer = v8.swap_chain()->GetCurrentBackBufferIndex();
        REQUIRE(sdr.add_texture(v8, d, 7, solid(8, 8, 200, 64, 16, 255)), 62);
        REQUIRE(v8.swap_chain()->GetCurrentBackBufferIndex() == sdr_buffer, 120); // upload presents nothing
        REQUIRE(sdr.add_texture(v8, d, 9, solid(4, 4, 1, 2, 3, 255)), 121);
        REQUIRE(sdr.remove_texture(v8, d, 9) && !sdr.has_texture(9), 122);
        REQUIRE(v8.swap_chain()->GetCurrentBackBufferIndex() == sdr_buffer, 123); // nor does removal
        // Texture 7 only: the overlay's texture 8 is the HDR preview's, not this one's.
        const std::vector<mtb::sprites::RenderSprite> own{overlay[0]};
        REQUIRE(sdr.stage_frame(v8, d, background, {0, 0}, 1.0, scene, {}, {}, 96, 64, false, own), 63);
        REQUIRE(!sdr.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 64, 48, false, own), 64);
        REQUIRE(v10.frame_ready(), 65);
        sdr.reset_after_fence();
    }

    // 7. The HDR probe sees the 10-bit chain; HDR10 only where the output is really in HDR mode.
    {
        const auto facts = mtb::hdr::query_display_facts(w10, v10.swap_chain());
        REQUIRE(facts.swap_chain_queried && facts.swap_chain_format == mtb::hdr::SwapFormat::Rgb10A2Unorm, 70);
        mtb::hdr::HdrPreferences want; want.hdr_requested = true;
        const auto decision = mtb::hdr::decide_output(facts, want);
        std::printf("10-bit preview viewport: %ls\n", mtb::hdr::status_text(decision).c_str());
        REQUIRE(decision.mode == mtb::hdr::OutputMode::Sdr ||
                    facts.color_space == mtb::hdr::OutputColorSpace::Hdr10G2084P2020, 71);
    }

    // 8. Texture removal in HDR mode, then reset and an SDR start on the same object.
    REQUIRE(preview.remove_texture(v10, d, 8) && !preview.has_texture(8) && preview.has_texture(7), 80);
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 64, 48, false,
                            {overlay[0]}), 81);
    // Restore SDR with the cache intact, including when import has already reset the preview.
    mtb::hdr::PreviewOutput output_switch;
    REQUIRE(output_switch.update(w10, v10, d, preview, false, 64, 48), 107);
    REQUIRE(!preview.hdr() && preview.has_texture(7) && v10.format() == DXGI_FORMAT_R8G8B8A8_UNORM, 108);
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 64, 48, false, {overlay[0]}), 109);
    preview.reset_after_fence();
    v10.stop();
    REQUIRE(v10.start(d, w10, 64, 48, DXGI_FORMAT_R10G10B10A2_UNORM), 110);
    REQUIRE(output_switch.update(w10, v10, d, preview, false, 64, 48), 111);
    REQUIRE(v10.format() == DXGI_FORMAT_R8G8B8A8_UNORM, 112);
    v10.stop();
    REQUIRE(v10.start(d, w10, 64, 48, DXGI_FORMAT_R10G10B10A2_UNORM), 113);
    preview.reset_after_fence();
    REQUIRE(!preview.hdr() && !preview.has_texture(7), 82);
    REQUIRE(preview.start(d, 4, DXGI_FORMAT_R10G10B10A2_UNORM) && !preview.hdr(), 83);
    REQUIRE(preview.add_texture(v10, d, 7, solid(8, 8, 200, 64, 16, 255)), 84);
    REQUIRE(preview.stage_frame(v10, d, background, {0, 0}, 1.0, scene, {}, {}, 64, 48, false, {overlay[0]}), 85);

    const UINT64 errors = debug_layer ? debug_errors(d.device()) : 0;
    std::printf("debug layer %s, %llu errors\n", debug_layer ? "on" : "not installed", errors);
    REQUIRE(errors == 0, 90);

    v8.stop();
    v10.stop();
    preview.reset_after_fence();
    DestroyWindow(w8);
    DestroyWindow(w10);
    std::printf("dx12_character_preview_hdr_test: ok (WARP/CI, not hardware)\n");
    return 0;
}
