// Sprites through the HDR scene frame (Core/dx12_hdr_sprite_frame.hpp) on
// WARP, with the D3D12 debug layer when it is installed:
//  - a sprite pipeline built for the RGBA16F scene decodes sRGB texels to
//    linear light, and one built for a back buffer does not;
//  - an opaque sprite and a half-transparent white sprite drawn into the
//    scene and encoded to an R10G10B10A2_UNORM output match the CPU
//    reference (sRGB decode, linear-light blend over the background,
//    hdr::encode_pixel) within one 10-bit code, for three output settings;
//  - an 8-bit or 10-bit sprite pipeline, a batch naming an unbound texture
//    and an unstarted scene frame are refused before anything is recorded;
//  - a 10-bit Dx12Viewport presents three frames through it and follows a
//    resize; an 8-bit viewport is refused and stays usable.
// WARP/CI only: not AMD hardware and no HDR display; the swap chain's colour
// space is not switched to PQ here.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_fence.hpp"
#include "../Source/Core/dx12_hdr_sprite_frame.hpp"
#include "../Source/Core/dx12_sprite_upload.hpp"
#include "../Source/Core/dx12_viewport.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace mtb;
using hdr::Dx12HdrSceneFrame;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
struct Gpu {
    Dx12Device* d = nullptr;
    Dx12Fence fence;
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;
    bool start(Dx12Device& dev) {
        d = &dev;
        return fence.start(dev) &&
               SUCCEEDED(dev.device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                              IID_PPV_ARGS(alloc.GetAddressOf()))) &&
               SUCCEEDED(dev.device()->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr,
                                                         IID_PPV_ARGS(list.GetAddressOf()))) &&
               SUCCEEDED(list->Close());
    }
    bool begin() { return SUCCEEDED(alloc->Reset()) && SUCCEEDED(list->Reset(alloc.Get(), nullptr)); }
    bool submit() {
        if (FAILED(list->Close())) return false;
        ID3D12CommandList* l[] = {list.Get()};
        d->queue()->ExecuteCommandLists(1, l);
        return fence.wait_idle(*d);
    }
};

ComPtr<ID3D12Resource> texture(ID3D12Device* dev, DXGI_FORMAT f, UINT w, UINT h) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h;
    rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.Format = f; rd.SampleDesc.Count = 1;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    ComPtr<ID3D12Resource> r;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
                                            IID_PPV_ARGS(r.GetAddressOf()))))
        return {};
    return r;
}
ComPtr<ID3D12Resource> readback_buffer(ID3D12Device* dev, UINT64 size) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = size; rd.Height = 1;
    rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> r;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                            IID_PPV_ARGS(r.GetAddressOf()))))
        return {};
    return r;
}
void barrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x{}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r;
    x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; x.Transition.StateBefore = a;
    x.Transition.StateAfter = b; l->ResourceBarrier(1, &x);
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

constexpr UINT W = 24, H = 8;
// Texel colours (sRGB-encoded 8-bit, straight alpha), one solid texture each.
constexpr std::uint8_t kOpaque[4] = {200, 64, 16, 255};
constexpr std::uint8_t kHalfWhite[4] = {255, 255, 255, 128};
constexpr std::uint64_t kOpaqueId = 11, kHalfId = 12;

// Opaque: pixels 0..11 (NDC x -1..0). Half white: pixels 12..17 (NDC x 0..0.5).
// Edges fall between pixel centres, so coverage is exact. Pixels 18..23 keep
// the scene frame's clear colour.
void quad(sprites::VertexBatch& b, std::uint64_t id, float x0, float x1) {
    const auto first = std::uint32_t(b.vertices.size());
    const sprites::Vertex v[6] = {{x0, 1, 0, 0}, {x1, 1, 1, 0}, {x0, -1, 0, 1},
                                  {x1, 1, 1, 0}, {x1, -1, 1, 1}, {x0, -1, 0, 1}};
    for (const auto& x : v) b.vertices.push_back(x);
    b.ranges.push_back({id, first, 6});
}

float lin(std::uint8_t c) { return Dx12HdrSceneFrame::srgb_to_linear(float(c) / 255.0f); }

hdr::Rgb expected(const Dx12HdrSceneFrame& f, UINT x) {
    const float* bg = f.clear_color();
    if (x < 12) return {lin(kOpaque[0]), lin(kOpaque[1]), lin(kOpaque[2])};
    if (x < 18) {
        const float a = float(kHalfWhite[3]) / 255.0f;
        return {a * lin(kHalfWhite[0]) + (1 - a) * bg[0], a * lin(kHalfWhite[1]) + (1 - a) * bg[1],
                a * lin(kHalfWhite[2]) + (1 - a) * bg[2]};
    }
    return {bg[0], bg[1], bg[2]};
}

struct Result { int max_diff = 0; int over_one = 0; bool alpha_ok = true; };

bool compare(Gpu& g, ID3D12Resource* out, const Dx12HdrSceneFrame& f, const hdr::OutputSettings& s, Result& r) {
    auto* dev = g.d->device();
    const auto desc = out->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; UINT64 bytes = 0;
    dev->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &bytes);
    auto rb = readback_buffer(dev, bytes);
    if (!rb || !g.begin()) return false;
    barrier(g.list.Get(), out, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION dst{rb.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    dst.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src{out, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    src.SubresourceIndex = 0;
    g.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    barrier(g.list.Get(), out, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (!g.submit()) return false;
    void* raw = nullptr; D3D12_RANGE all{0, SIZE_T(bytes)};
    if (FAILED(rb->Map(0, &all, &raw))) return false;
    r = {};
    for (UINT y = 0; y < desc.Height; ++y)
        for (UINT x = 0; x < UINT(desc.Width); ++x) {
            UINT32 v = 0;
            std::memcpy(&v, static_cast<const char*>(raw) + fp.Offset + std::size_t(y) * fp.Footprint.RowPitch + x * 4, 4);
            const hdr::Rgb e = hdr::encode_pixel(expected(f, x), hdr::Rgba{}, s);
            const int want[3] = {hdr::to_10bit(e.r), hdr::to_10bit(e.g), hdr::to_10bit(e.b)};
            const int got[3] = {int(v & 1023u), int((v >> 10) & 1023u), int((v >> 20) & 1023u)};
            for (int c = 0; c < 3; ++c) {
                const int diff = std::abs(want[c] - got[c]);
                if (diff > r.max_diff) r.max_diff = diff;
                if (diff > 1 && ++r.over_one <= 8)
                    std::printf("  pixel (%u,%u) ch %d: gpu %d cpu %d\n", x, y, c, got[c], want[c]);
            }
            if ((v >> 30) != 3u) r.alpha_ok = false;
        }
    D3D12_RANGE none{0, 0};
    rb->Unmap(0, &none);
    return true;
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
    Dx12Device d;
    if (!d.start_warp()) { std::printf("SKIP: no WARP device\n"); return 77; }
    auto* dev = d.device();
    Gpu g;
    REQUIRE(g.start(d), 1);

    // 1. Pipelines: only the scene format decodes to linear light.
    sprites::Dx12SpritePipeline scene_pipe, pipe8, pipe10;
    REQUIRE(scene_pipe.start(dev, Dx12HdrSceneFrame::kSceneFormat), 2);
    REQUIRE(scene_pipe.linear_output && scene_pipe.format == DXGI_FORMAT_R16G16B16A16_FLOAT, 3);
    REQUIRE(pipe8.start(dev, DXGI_FORMAT_R8G8B8A8_UNORM) && !pipe8.linear_output, 4);
    REQUIRE(pipe10.start(dev, DXGI_FORMAT_R10G10B10A2_UNORM) && !pipe10.linear_output, 5);
    REQUIRE(sprites::hdr_sprite_pipeline(scene_pipe) && !sprites::hdr_sprite_pipeline(pipe8) &&
                !sprites::hdr_sprite_pipeline(pipe10) && !sprites::hdr_sprite_pipeline(sprites::Dx12SpritePipeline{}), 6);

    // 2. Two solid 4x4 textures, uploaded and bound.
    sprites::Dx12SpriteTextures textures;
    REQUIRE(textures.start(dev, 4), 7);
    sprites::TextureUpload up_opaque, up_half;
    {
        std::vector<std::uint8_t> a(4 * 4 * 4), b(4 * 4 * 4);
        for (std::size_t i = 0; i < a.size(); ++i) { a[i] = kOpaque[i % 4]; b[i] = kHalfWhite[i % 4]; }
        REQUIRE(g.begin(), 8);
        REQUIRE(sprites::record_texture_upload(dev, g.list.Get(), 4, 4, a.data(), a.size(), up_opaque), 9);
        REQUIRE(sprites::record_texture_upload(dev, g.list.Get(), 4, 4, b.data(), b.size(), up_half), 10);
        REQUIRE(g.submit(), 11);
        REQUIRE(textures.bind(dev, 0, up_opaque.texture.Get()) && textures.bind(dev, 1, up_half.texture.Get()), 12);
    }
    const std::vector<sprites::TextureSlot> slots{{kOpaqueId, 0}, {kHalfId, 1}};
    sprites::VertexBatch batch;
    quad(batch, kOpaqueId, -1.0f, 0.0f);
    quad(batch, kHalfId, 0.0f, 0.5f);
    sprites::Dx12SpriteBuffer buffer;
    REQUIRE(sprites::upload_vertices(dev, batch, buffer), 13);

    // 3. Frames into an offscreen 10-bit output match the CPU reference.
    Dx12HdrSceneFrame frame;
    REQUIRE(frame.start(dev, W, H), 14);
    auto out = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W, H);
    REQUIRE(out, 15);
    D3D12_DESCRIPTOR_HEAP_DESC rh{}; rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; rh.NumDescriptors = 1;
    ComPtr<ID3D12DescriptorHeap> rtvs;
    REQUIRE(SUCCEEDED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(rtvs.GetAddressOf()))), 16);
    const auto rtv = rtvs->GetCPUDescriptorHandleForHeapStart();
    dev->CreateRenderTargetView(out.Get(), nullptr, rtv);
    const hdr::OutputSettings settings[] = {
        {200.f, 200.f, 1000.f, 0.75f},
        {100.f, 250.f, 400.f, 0.5f},
        {80.f, 0.f, 10000.f, 0.9f},
    };
    int step = 20;
    for (const auto& s : settings) {
        REQUIRE(g.begin(), step);
        REQUIRE(sprites::record_sprites_hdr(g.list.Get(), frame, out.Get(), rtv, s, scene_pipe, buffer, batch,
                                            textures, slots), step + 1);
        REQUIRE(g.submit(), step + 2);
        Result r{};
        REQUIRE(compare(g, out.Get(), frame, s, r), step + 3);
        std::printf("paper %.0f, peak %.0f, knee %.2f: max code diff %d\n", s.paper_white_nits, s.display_peak_nits,
                    s.knee, r.max_diff);
        REQUIRE(r.over_one == 0 && r.alpha_ok, step + 4);
        step += 5;
    }
    // An empty batch draws only the background.
    {
        REQUIRE(g.begin(), 40);
        REQUIRE(sprites::record_sprites_hdr(g.list.Get(), frame, out.Get(), rtv, hdr::OutputSettings{}, scene_pipe,
                                            sprites::Dx12SpriteBuffer{}, sprites::VertexBatch{}, textures, slots), 41);
        REQUIRE(g.submit(), 42);
    }

    // 4. Refusals record nothing: the list closes empty and runs.
    {
        REQUIRE(g.begin(), 50);
        auto* l = g.list.Get();
        const hdr::OutputSettings ok{};
        REQUIRE(!sprites::record_sprites_hdr(l, frame, out.Get(), rtv, ok, pipe8, buffer, batch, textures, slots), 51);
        REQUIRE(!sprites::record_sprites_hdr(l, frame, out.Get(), rtv, ok, pipe10, buffer, batch, textures, slots), 52);
        const std::vector<sprites::TextureSlot> missing{{kOpaqueId, 0}};
        REQUIRE(!sprites::record_sprites_hdr(l, frame, out.Get(), rtv, ok, scene_pipe, buffer, batch, textures, missing), 53);
        sprites::VertexBatch longer = batch;
        quad(longer, kOpaqueId, 0.5f, 1.0f); // more vertices than the uploaded buffer holds
        REQUIRE(!sprites::record_sprites_hdr(l, frame, out.Get(), rtv, ok, scene_pipe, buffer, longer, textures, slots), 54);
        Dx12HdrSceneFrame unstarted;
        REQUIRE(!sprites::record_sprites_hdr(l, unstarted, out.Get(), rtv, ok, scene_pipe, buffer, batch, textures, slots), 55);
        REQUIRE(!sprites::record_sprites_hdr(nullptr, frame, out.Get(), rtv, ok, scene_pipe, buffer, batch, textures, slots), 56);
        REQUIRE(g.submit(), 57);
    }

    // 5. A 10-bit Dx12Viewport through the scene frame (hidden window, WARP swap chain).
    {
        WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"MtbHdrSpriteFrameTest";
        RegisterClassW(&wc);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"hdr sprites", WS_OVERLAPPEDWINDOW, 0, 0, 96, 64, nullptr,
                                  nullptr, wc.hInstance, nullptr);
        REQUIRE(hwnd != nullptr, 60);
        Dx12Viewport v;
        REQUIRE(v.start(d, hwnd, 96, 64, DXGI_FORMAT_R10G10B10A2_UNORM), 61);
        Dx12HdrSceneFrame vf;
        REQUIRE(vf.start(dev, 96, 64), 62);
        const hdr::OutputSettings s{};
        for (int i = 0; i < 3; ++i)
            REQUIRE(sprites::present_sprites_hdr(v, d, vf, s, scene_pipe, buffer, batch, textures, slots), 63 + i);
        // A scene frame of another size is refused before the frame; the viewport stays usable.
        REQUIRE(v.resize(d, 128, 80), 66);
        REQUIRE(!sprites::present_sprites_hdr(v, d, vf, s, scene_pipe, buffer, batch, textures, slots, false), 67);
        REQUIRE(v.frame_ready() && vf.resize(dev, 128, 80), 68);
        REQUIRE(sprites::present_sprites_hdr(v, d, vf, s, scene_pipe, buffer, batch, textures, slots, false), 69);
        // A back-buffer pipeline is refused.
        REQUIRE(!sprites::present_sprites_hdr(v, d, vf, s, pipe10, buffer, batch, textures, slots, false), 70);
        // An 8-bit viewport is refused and still presents its own frames.
        HWND hwnd8 = CreateWindowW(wc.lpszClassName, L"8-bit", WS_OVERLAPPEDWINDOW, 0, 0, 96, 64, nullptr, nullptr,
                                   wc.hInstance, nullptr);
        Dx12Viewport v8;
        REQUIRE(hwnd8 && v8.start(d, hwnd8, 128, 80), 71);
        REQUIRE(!sprites::present_sprites_hdr(v8, d, vf, s, scene_pipe, buffer, batch, textures, slots, false), 72);
        REQUIRE(v8.frame_ready() && v8.clear_frame(d, false), 73);
        v8.stop();
        vf.stop();
        v.stop();
        DestroyWindow(hwnd8);
        DestroyWindow(hwnd);
    }

    const UINT64 errors = debug_layer ? debug_errors(dev) : 0;
    std::printf("debug layer %s, %llu errors\n", debug_layer ? "on" : "not installed", errors);
    REQUIRE(errors == 0, 90);
    frame.stop();
    std::printf("dx12_hdr_sprite_frame_test: ok (WARP/CI, not hardware)\n");
    return 0;
}
