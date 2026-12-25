// GPU HDR10 encode pass against the CPU reference (hdr::encode_pixel and
// hdr::to_10bit), on WARP with the D3D12 debug layer when it is installed.
// Draws linear Rec.709 scene and premultiplied HUD textures into an
// offscreen R10G10B10A2_UNORM target and compares every code. WARP/CI only:
// this checks the arithmetic, not AMD hardware or an HDR display.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_fence.hpp"
#include "../Source/Core/dx12_hdr_encode_pass.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace mtb::hdr;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
constexpr UINT W = 32, H = 6;
const float kNaN = std::numeric_limits<float>::quiet_NaN();
const float kInf = std::numeric_limits<float>::infinity();

struct Gpu {
    mtb::Dx12Device* d;
    mtb::Dx12Fence fence;
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;
    bool start(mtb::Dx12Device& dev) {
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

ComPtr<ID3D12Resource> texture(ID3D12Device* dev, DXGI_FORMAT f, UINT w, UINT h, D3D12_RESOURCE_FLAGS flags,
                               D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h;
    rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.Format = f; rd.SampleDesc.Count = 1; rd.Flags = flags;
    ComPtr<ID3D12Resource> r;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(r.GetAddressOf()))))
        return {};
    return r;
}
ComPtr<ID3D12Resource> buffer(ID3D12Device* dev, UINT64 size, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = type;
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = size; rd.Height = 1;
    rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> r;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(r.GetAddressOf()))))
        return {};
    return r;
}
void barrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x{}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r;
    x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; x.Transition.StateBefore = a;
    x.Transition.StateAfter = b; l->ResourceBarrier(1, &x);
}

// RGBA32F texture filled from `px` (4 floats a pixel), left in PIXEL_SHADER_RESOURCE.
ComPtr<ID3D12Resource> upload_rgba32f(Gpu& g, const std::vector<float>& px, ComPtr<ID3D12Resource>& staging) {
    auto* dev = g.d->device();
    auto tex = texture(dev, DXGI_FORMAT_R32G32B32A32_FLOAT, W, H, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    if (!tex) return {};
    const auto desc = tex->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; UINT64 bytes = 0;
    dev->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &bytes);
    staging = buffer(dev, bytes, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
    void* raw = nullptr; D3D12_RANGE none{0, 0};
    if (!staging || FAILED(staging->Map(0, &none, &raw))) return {};
    for (UINT y = 0; y < H; ++y)
        std::memcpy(static_cast<char*>(raw) + fp.Offset + std::size_t(y) * fp.Footprint.RowPitch,
                    px.data() + std::size_t(y) * W * 4, W * 16);
    staging->Unmap(0, nullptr);
    if (!g.begin()) return {};
    D3D12_TEXTURE_COPY_LOCATION dst{tex.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    dst.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION src{staging.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    src.PlacedFootprint = fp;
    g.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    barrier(g.list.Get(), tex.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    return g.submit() ? tex : ComPtr<ID3D12Resource>{};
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

std::vector<float> make_scene() {
    std::vector<float> s(std::size_t(W) * H * 4);
    auto set = [&](UINT x, UINT y, float r, float g, float b) {
        float* p = &s[(std::size_t(y) * W + x) * 4]; p[0] = r; p[1] = g; p[2] = b; p[3] = 1;
    };
    for (UINT x = 0; x < W; ++x) {
        const float t = float(x) / float(W - 1);
        set(x, 0, t * 0.05f, t * 0.05f, t * 0.05f);                      // shadows
        set(x, 1, t * 12.f, t * 12.f, t * 12.f);                         // grey through the roll-off
        set(x, 2, t * 8.f, 0.3f + t, 0.02f);                              // colour, hue kept in the roll-off
        set(x, 3, 1e3f * t * t * t, 0.5f, 1e-4f);                         // far above the peak
        set(x, 4, std::pow(10.f, -6.f + 0.5f * float(x)), 0.f, 0.25f);   // 1e-6 .. 1e9 decades
    }
    const float specials[][3] = {{kNaN, 0.5f, 0.5f}, {-1.f, 0.5f, 2.f}, {kInf, 0.f, 0.f}, {kInf, kInf, kInf},
                                 {3.0e38f, 1.f, 0.f}, {-kInf, kNaN, 1.f}, {0.f, 0.f, 0.f}, {1.f, 1.f, 1.f}};
    for (UINT x = 0; x < W; ++x) {
        const auto& v = specials[x % 8];
        set(x, 5, v[0], v[1], v[2]);
    }
    return s;
}
std::vector<float> make_hud() {
    std::vector<float> h(std::size_t(W) * H * 4);
    const float alphas[] = {0.f, 0.25f, 0.5f, 1.f, kNaN, kInf, 0.75f};
    for (UINT y = 0; y < H; ++y)
        for (UINT x = 0; x < W; ++x) {
            float* p = &h[(std::size_t(y) * W + x) * 4];
            const float a = alphas[(x + y) % 7];
            const float k = std::isfinite(a) ? a : 0.5f;
            p[0] = 0.9f * k; p[1] = 0.4f * k; p[2] = 0.1f * k; p[3] = a;
            if (y == 5 && x % 9 == 0) p[0] = kInf;   // an inf HUD channel clamps to the peak
            if (y == 5 && x % 11 == 1) p[1] = kNaN;
        }
    return h;
}

struct Result { int max_diff = 0; int over_one = 0; bool alpha_ok = true; };

// Runs the pass, reads the target back, compares against the CPU reference.
bool run(Gpu& g, Dx12HdrEncodePass& pass, ID3D12DescriptorHeap* srv, ID3D12DescriptorHeap* rtv_heap,
         ID3D12Resource* scene, ID3D12Resource* hud, ID3D12Resource* out, const std::vector<float>& sp,
         const std::vector<float>& hp, const OutputSettings& s, Result& r) {
    auto* dev = g.d->device();
    const auto desc = out->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; UINT64 bytes = 0;
    dev->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &bytes);
    auto readback = buffer(dev, bytes, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    if (!readback || !g.begin()) return false;
    if (!pass.record(g.list.Get(), srv, srv->GetGPUDescriptorHandleForHeapStart(),
                     rtv_heap->GetCPUDescriptorHandleForHeapStart(), scene, hud, out, s)) {
        g.list->Close();
        return false;
    }
    barrier(g.list.Get(), out, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION dst{readback.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    dst.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src{out, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    src.SubresourceIndex = 0;
    g.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    barrier(g.list.Get(), out, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (!g.submit()) return false;
    void* raw = nullptr; D3D12_RANGE all{0, SIZE_T(bytes)};
    if (FAILED(readback->Map(0, &all, &raw))) return false;
    r = {};
    for (UINT y = 0; y < H; ++y)
        for (UINT x = 0; x < W; ++x) {
            UINT32 v = 0;
            std::memcpy(&v, static_cast<const char*>(raw) + fp.Offset + std::size_t(y) * fp.Footprint.RowPitch + x * 4, 4);
            const float* a = &sp[(std::size_t(y) * W + x) * 4];
            Rgba h{};
            if (hud) { const float* b = &hp[(std::size_t(y) * W + x) * 4]; h = Rgba{b[0], b[1], b[2], b[3]}; }
            const Rgb e = encode_pixel(Rgb{a[0], a[1], a[2]}, h, s);
            const int want[3] = {to_10bit(e.r), to_10bit(e.g), to_10bit(e.b)};
            const int got[3] = {int(v & 1023u), int((v >> 10) & 1023u), int((v >> 20) & 1023u)};
            for (int c = 0; c < 3; ++c) {
                const int diff = std::abs(want[c] - got[c]);
                if (diff > r.max_diff) r.max_diff = diff;
                if (diff > 1) {
                    if (++r.over_one <= 8)
                        std::printf("  pixel (%u,%u) ch %d: gpu %d cpu %d\n", x, y, c, got[c], want[c]);
                }
            }
            if ((v >> 30) != 3u) r.alpha_ok = false;
        }
    D3D12_RANGE none{0, 0};
    readback->Unmap(0, &none);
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
    mtb::Dx12Device d;
    if (!d.start_warp()) { std::printf("SKIP: no WARP device\n"); return 77; }
    auto* dev = d.device();
    Gpu g;
    REQUIRE(g.start(d), 1);

    Dx12HdrEncodePass pass;
    REQUIRE(!pass.ready(), 2);
    REQUIRE(!pass.start(nullptr), 3);
    REQUIRE(pass.start(dev) && pass.ready(), 4);
    REQUIRE(!pass.start(dev), 5); // started once

    const auto scene_px = make_scene();
    const auto hud_px = make_hud();
    ComPtr<ID3D12Resource> up_scene, up_hud;
    auto scene = upload_rgba32f(g, scene_px, up_scene);
    auto hud = upload_rgba32f(g, hud_px, up_hud);
    REQUIRE(scene && hud, 6);
    auto out = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W, H, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                       D3D12_RESOURCE_STATE_RENDER_TARGET);
    REQUIRE(out, 7);

    D3D12_DESCRIPTOR_HEAP_DESC sh{}; sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; sh.NumDescriptors = 2;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ComPtr<ID3D12DescriptorHeap> srv, srv_no_hud, srv_cpu, rtv;
    REQUIRE(SUCCEEDED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(srv.GetAddressOf()))) &&
                SUCCEEDED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(srv_no_hud.GetAddressOf()))), 8);
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    REQUIRE(SUCCEEDED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(srv_cpu.GetAddressOf()))), 9);
    D3D12_DESCRIPTOR_HEAP_DESC rh{}; rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; rh.NumDescriptors = 1;
    REQUIRE(SUCCEEDED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(rtv.GetAddressOf()))), 10);
    const UINT inc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    auto put = [&](ID3D12DescriptorHeap* heap, ID3D12Resource* a, ID3D12Resource* b) {
        auto h = heap->GetCPUDescriptorHandleForHeapStart();
        dev->CreateShaderResourceView(a, nullptr, h);
        h.ptr += inc;
        dev->CreateShaderResourceView(b, nullptr, h);
    };
    put(srv.Get(), scene.Get(), hud.Get());
    put(srv_no_hud.Get(), scene.Get(), scene.Get()); // second slot valid, not read
    put(srv_cpu.Get(), scene.Get(), hud.Get());
    dev->CreateRenderTargetView(out.Get(), nullptr, rtv->GetCPUDescriptorHandleForHeapStart());

    // 1. GPU codes match the CPU reference within one 10-bit code, with and without HUD.
    const OutputSettings settings[] = {
        {200.f, 200.f, 1000.f, 0.75f}, // defaults
        {100.f, 250.f, 400.f, 0.5f},   // dim display, bright HUD
        {80.f, 0.f, 10000.f, 0.9f},    // full PQ range, HUD at 0 nits
    };
    int step = 20;
    for (const auto& s : settings) {
        Result with{}, without{};
        REQUIRE(run(g, pass, srv.Get(), rtv.Get(), scene.Get(), hud.Get(), out.Get(), scene_px, hud_px, s, with), step);
        REQUIRE(run(g, pass, srv_no_hud.Get(), rtv.Get(), scene.Get(), nullptr, out.Get(), scene_px, hud_px, s, without),
                step + 1);
        std::printf("paper %.0f, hud %.0f, peak %.0f, knee %.2f: max code diff %d with HUD, %d without\n",
                    s.paper_white_nits, s.hud_nits, s.display_peak_nits, s.knee, with.max_diff, without.max_diff);
        REQUIRE(with.over_one == 0 && without.over_one == 0, step + 2);
        REQUIRE(with.alpha_ok && without.alpha_ok, step + 3);
        step += 4;
    }

    // 2. Refusals record nothing.
    {
        REQUIRE(g.begin(), 40);
        auto* l = g.list.Get();
        const auto gpu = srv->GetGPUDescriptorHandleForHeapStart();
        const auto cpu = rtv->GetCPUDescriptorHandleForHeapStart();
        OutputSettings bad{200.f, 200.f, 1000.f, 1.0f};
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, scene.Get(), hud.Get(), out.Get(), bad), 41);
        bad = {200.f, 200.f, 20000.f, 0.75f};
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, scene.Get(), hud.Get(), out.Get(), bad), 42);
        const OutputSettings ok{};
        auto narrow_tex = texture(dev, DXGI_FORMAT_R32G32B32A32_FLOAT, W / 2, H, D3D12_RESOURCE_FLAG_NONE,
                             D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        auto out8 = texture(dev, DXGI_FORMAT_R8G8B8A8_UNORM, W, H, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                            D3D12_RESOURCE_STATE_RENDER_TARGET);
        auto out_no_rt = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W, H, D3D12_RESOURCE_FLAG_NONE,
                                 D3D12_RESOURCE_STATE_COMMON);
        auto scene8 = texture(dev, DXGI_FORMAT_R8G8B8A8_UNORM, W, H, D3D12_RESOURCE_FLAG_NONE,
                              D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        REQUIRE(narrow_tex && out8 && out_no_rt && scene8, 43);
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, narrow_tex.Get(), nullptr, out.Get(), ok), 44);      // scene size
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, scene.Get(), narrow_tex.Get(), out.Get(), ok), 45);  // HUD size
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, scene.Get(), nullptr, out8.Get(), ok), 46);     // 8-bit target
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, scene.Get(), nullptr, out_no_rt.Get(), ok), 47);
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, scene8.Get(), nullptr, out.Get(), ok), 48);    // 8-bit scene
        REQUIRE(!pass.record(l, srv_cpu.Get(), gpu, cpu, scene.Get(), nullptr, out.Get(), ok), 49); // not shader-visible
        REQUIRE(!pass.record(l, nullptr, gpu, cpu, scene.Get(), nullptr, out.Get(), ok), 50);
        REQUIRE(!pass.record(l, srv.Get(), gpu, cpu, nullptr, nullptr, out.Get(), ok), 51);
        REQUIRE(!pass.record(nullptr, srv.Get(), gpu, cpu, scene.Get(), nullptr, out.Get(), ok), 52);
        Dx12HdrEncodePass unstarted;
        REQUIRE(!unstarted.record(l, srv.Get(), gpu, cpu, scene.Get(), nullptr, out.Get(), ok), 53);
        REQUIRE(g.submit(), 54); // an empty list still closes and runs
    }

    const UINT64 errors = debug_layer ? debug_errors(dev) : 0;
    std::printf("debug layer %s, %llu errors\n", debug_layer ? "on" : "not installed", errors);
    REQUIRE(errors == 0, 60);
    pass.reset_after_fence();
    REQUIRE(!pass.ready(), 61);
    std::printf("dx12_hdr_encode_pass_test: ok (WARP/CI, not hardware)\n");
    return 0;
}
