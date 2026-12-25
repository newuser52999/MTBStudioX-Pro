// HDR scene frame (Core/dx12_hdr_scene_frame.hpp) on WARP, with the D3D12
// debug layer when it is installed: a frame drawn into the RGBA16F scene
// target and encoded into an R10G10B10A2_UNORM output matches the CPU
// reference (hdr::encode_pixel) within one 10-bit code; refusals record
// nothing; the target follows a resize; and a 10-bit Dx12Viewport frame
// runs through it. WARP/CI only: not AMD hardware and no HDR display; the
// swap chain's colour space is not switched to PQ here.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_fence.hpp"
#include "../Source/Core/dx12_hdr_scene_frame.hpp"
#include "../Source/Core/dx12_viewport.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace mtb::hdr;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
struct Gpu {
    mtb::Dx12Device* d = nullptr;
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

// Coloured boxes the scene recorder clears into the scene target (linear
// Rec.709, 1.0 = paper white). Values are exact in half float; the rest of
// the target keeps the frame's clear colour.
struct Box { LONG x0, y0, x1, y1; float c[4]; };
const Box kBoxes[] = {
    {0, 0, 8, 4, {1.0f, 1.0f, 1.0f, 1.0f}},       // paper white
    {8, 0, 16, 4, {4.0f, 1.0f, 0.25f, 1.0f}},     // bright, into the roll-off
    {16, 0, 24, 4, {48.0f, 48.0f, 48.0f, 1.0f}},  // far above the peak
    {0, 4, 12, 8, {0.125f, 0.5f, 0.0f, 1.0f}},    // dim colour
    {12, 4, 20, 8, {0.0f, 0.0f, 2.0f, 1.0f}},     // saturated blue
};

Rgb expected_scene(const Dx12HdrSceneFrame& f, UINT x, UINT y) {
    for (const auto& b : kBoxes)
        if (LONG(x) >= b.x0 && LONG(x) < b.x1 && LONG(y) >= b.y0 && LONG(y) < b.y1) return {b.c[0], b.c[1], b.c[2]};
    const float* c = f.clear_color();
    return {c[0], c[1], c[2]};
}

bool draw_boxes(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
    for (const auto& b : kBoxes) {
        const D3D12_RECT r{b.x0, b.y0, b.x1, b.y1};
        l->ClearRenderTargetView(rtv, b.c, 1, &r);
    }
    return true;
}

struct Result { int max_diff = 0; int over_one = 0; bool alpha_ok = true; };

// One frame into `out` (in RENDER_TARGET), read back and compared with the CPU reference.
bool run(Gpu& g, const Dx12HdrSceneFrame& f, ID3D12Resource* out, D3D12_CPU_DESCRIPTOR_HANDLE rtv,
         const OutputSettings& s, Result& r) {
    auto* dev = g.d->device();
    const auto desc = out->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; UINT64 bytes = 0;
    dev->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &bytes);
    auto rb = readback_buffer(dev, bytes);
    if (!rb || !g.begin()) return false;
    if (!f.record(g.list.Get(), out, rtv, s, draw_boxes)) { g.list->Close(); return false; }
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
            const Rgb e = encode_pixel(expected_scene(f, x, y), Rgba{}, s);
            const int want[3] = {to_10bit(e.r), to_10bit(e.g), to_10bit(e.b)};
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
    mtb::Dx12Device d;
    if (!d.start_warp()) { std::printf("SKIP: no WARP device\n"); return 77; }
    auto* dev = d.device();
    Gpu g;
    REQUIRE(g.start(d), 1);

    // 1. Start: sizes are checked, one start only.
    constexpr UINT W = 24, H = 8;
    Dx12HdrSceneFrame frame;
    REQUIRE(!frame.ready(), 2);
    REQUIRE(!frame.start(nullptr, W, H), 3);
    REQUIRE(!frame.start(dev, 0, H) && !frame.start(dev, W, 0), 4);
    REQUIRE(!frame.start(dev, Dx12HdrSceneFrame::kMaxSide + 1, H), 5);
    REQUIRE(!frame.ready(), 6);
    REQUIRE(frame.start(dev, W, H) && frame.ready(), 7);
    REQUIRE(!frame.start(dev, W, H), 8);
    REQUIRE(frame.width() == W && frame.height() == H, 9);
    {
        const auto sd = frame.scene()->GetDesc();
        REQUIRE(sd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT && sd.Width == W && sd.Height == H, 10);
        // The SDR background, in linear light.
        REQUIRE(std::fabs(frame.clear_color()[0] - 0.0030960f) < 1e-5f, 11);
        REQUIRE(std::fabs(Dx12HdrSceneFrame::srgb_to_linear(1.0f) - 1.0f) < 1e-6f, 12);
    }

    auto out = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W, H, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                       D3D12_RESOURCE_STATE_RENDER_TARGET);
    REQUIRE(out, 13);
    D3D12_DESCRIPTOR_HEAP_DESC rh{}; rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; rh.NumDescriptors = 4;
    ComPtr<ID3D12DescriptorHeap> rtvs;
    REQUIRE(SUCCEEDED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(rtvs.GetAddressOf()))), 14);
    const UINT rtv_inc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    auto rtv_at = [&](UINT i) { auto h = rtvs->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * rtv_inc; return h; };
    dev->CreateRenderTargetView(out.Get(), nullptr, rtv_at(0));

    // 2. Frames match the CPU reference within one 10-bit code, twice per
    //    setting (the scene target is back in PIXEL_SHADER_RESOURCE after each).
    const OutputSettings settings[] = {
        {200.f, 200.f, 1000.f, 0.75f},
        {100.f, 250.f, 400.f, 0.5f},
        {80.f, 0.f, 10000.f, 0.9f},
    };
    int step = 20;
    for (const auto& s : settings) {
        for (int repeat = 0; repeat < 2; ++repeat) {
            Result r{};
            REQUIRE(run(g, frame, out.Get(), rtv_at(0), s, r), step);
            REQUIRE(r.over_one == 0 && r.alpha_ok, step + 1);
            if (repeat == 0)
                std::printf("paper %.0f, peak %.0f, knee %.2f: max code diff %d\n", s.paper_white_nits,
                            s.display_peak_nits, s.knee, r.max_diff);
            step += 2;
        }
    }

    // 3. Refusals record nothing; a failing scene recorder fails the frame.
    {
        auto out8 = texture(dev, DXGI_FORMAT_R8G8B8A8_UNORM, W, H, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                            D3D12_RESOURCE_STATE_RENDER_TARGET);
        auto out_small = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W / 2, H, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                                 D3D12_RESOURCE_STATE_RENDER_TARGET);
        auto out_no_rt = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W, H, D3D12_RESOURCE_FLAG_NONE,
                                 D3D12_RESOURCE_STATE_COMMON);
        REQUIRE(out8 && out_small && out_no_rt, 40);
        const OutputSettings ok{};
        OutputSettings bad{200.f, 200.f, 1000.f, 1.0f};
        REQUIRE(g.begin(), 41);
        auto* l = g.list.Get();
        REQUIRE(!frame.record(l, out8.Get(), rtv_at(0), ok), 42);
        REQUIRE(!frame.record(l, out_small.Get(), rtv_at(0), ok), 43);
        REQUIRE(!frame.record(l, out_no_rt.Get(), rtv_at(0), ok), 44);
        REQUIRE(!frame.record(l, out.Get(), rtv_at(0), bad), 45);
        REQUIRE(!frame.record(l, nullptr, rtv_at(0), ok), 46);
        REQUIRE(!frame.record(l, out.Get(), D3D12_CPU_DESCRIPTOR_HANDLE{}, ok), 47);
        REQUIRE(!frame.record(nullptr, out.Get(), rtv_at(0), ok), 48);
        Dx12HdrSceneFrame unstarted;
        REQUIRE(!unstarted.record(l, out.Get(), rtv_at(0), ok), 49);
        REQUIRE(g.submit(), 50); // nothing was recorded: the empty list runs

        REQUIRE(g.begin(), 51);
        REQUIRE(!frame.record(g.list.Get(), out.Get(), rtv_at(0), ok,
                              [](ID3D12GraphicsCommandList*, D3D12_CPU_DESCRIPTOR_HANDLE) { return false; }), 52);
        REQUIRE(SUCCEEDED(g.list->Close()), 53); // dropped, not executed
        Result r{};
        REQUIRE(run(g, frame, out.Get(), rtv_at(0), ok, r) && r.over_one == 0, 54); // still in its starting state
    }

    // 4. Resize (after the fence): same size is a no-op, a new size follows the output.
    {
        REQUIRE(frame.resize(dev, W, H), 60);
        REQUIRE(!frame.resize(dev, 0, H), 61);
        REQUIRE(frame.ready() && frame.width() == W, 62); // refused size: untouched
        constexpr UINT W2 = 40, H2 = 12;
        REQUIRE(frame.resize(dev, W2, H2) && frame.width() == W2 && frame.height() == H2, 63);
        auto out2 = texture(dev, DXGI_FORMAT_R10G10B10A2_UNORM, W2, H2, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                            D3D12_RESOURCE_STATE_RENDER_TARGET);
        REQUIRE(out2, 64);
        dev->CreateRenderTargetView(out2.Get(), nullptr, rtv_at(1));
        Result r{};
        REQUIRE(run(g, frame, out2.Get(), rtv_at(1), OutputSettings{}, r), 65);
        REQUIRE(r.over_one == 0 && r.alpha_ok, 66);
        REQUIRE(g.begin(), 67);
        REQUIRE(!frame.record(g.list.Get(), out.Get(), rtv_at(0), OutputSettings{}), 68); // old size refused
        REQUIRE(g.submit(), 69);
    }

    // 5. Through a 10-bit Dx12Viewport frame (hidden window, WARP swap chain).
    {
        WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"MtbHdrSceneFrameTest";
        RegisterClassW(&wc);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"hdr scene frame", WS_OVERLAPPEDWINDOW, 0, 0, 96, 64, nullptr,
                                  nullptr, wc.hInstance, nullptr);
        REQUIRE(hwnd != nullptr, 70);
        mtb::Dx12Viewport v;
        REQUIRE(v.back_buffer() == nullptr && v.back_buffer_rtv().ptr == 0, 71);
        REQUIRE(v.start(d, hwnd, 96, 64, DXGI_FORMAT_R10G10B10A2_UNORM), 72);
        Dx12HdrSceneFrame vf;
        REQUIRE(vf.start(dev, 96, 64), 73);
        int drawn = 0;
        auto record = [&](ID3D12GraphicsCommandList* l) {
            return vf.record(l, v.back_buffer(), v.back_buffer_rtv(), OutputSettings{},
                             [&](ID3D12GraphicsCommandList* sl, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
                                 ++drawn;
                                 return draw_boxes(sl, rtv);
                             });
        };
        for (int i = 0; i < 3; ++i) REQUIRE(v.clear_frame(d, true, record), 74 + i); // both back buffers, then reuse
        REQUIRE(drawn == 3, 77);
        // Resize: the viewport waits idle, then the scene frame follows.
        REQUIRE(v.resize(d, 128, 80) && vf.resize(dev, 128, 80), 78);
        REQUIRE(v.clear_frame(d, false, record), 79);
        // An 8-bit viewport is refused by the scene frame; the frame fails, the viewport stays usable.
        mtb::Dx12Viewport v8;
        HWND hwnd8 = CreateWindowW(wc.lpszClassName, L"8-bit", WS_OVERLAPPEDWINDOW, 0, 0, 96, 64, nullptr, nullptr,
                                   wc.hInstance, nullptr);
        REQUIRE(hwnd8 && v8.start(d, hwnd8, 128, 80), 80);
        auto record8 = [&](ID3D12GraphicsCommandList* l) {
            return vf.record(l, v8.back_buffer(), v8.back_buffer_rtv(), OutputSettings{});
        };
        REQUIRE(!v8.clear_frame(d, false, record8), 81);
        REQUIRE(v8.clear_frame(d, false), 82);
        v8.stop();
        vf.stop();
        REQUIRE(!vf.ready() && vf.width() == 0, 83);
        v.stop();
        DestroyWindow(hwnd8);
        DestroyWindow(hwnd);
    }

    const UINT64 errors = debug_layer ? debug_errors(dev) : 0;
    std::printf("debug layer %s, %llu errors\n", debug_layer ? "on" : "not installed", errors);
    REQUIRE(errors == 0, 90);
    frame.stop();
    REQUIRE(!frame.ready(), 91);
    std::printf("dx12_hdr_scene_frame_test: ok (WARP/CI, not hardware)\n");
    return 0;
}
