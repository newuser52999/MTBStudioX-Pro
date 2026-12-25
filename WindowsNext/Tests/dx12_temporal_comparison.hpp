#pragma once
// MTB LSR temporal upscaler on DirectX 12: the compute pass must match the
// CPU reference over a run of frames. WARP (software), so this proves the
// pass is correct, not that it is fast or has run on AMD hardware.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_fence.hpp"
#include "../Source/Core/dx12_temporal_upscale.hpp"
#include "lsr_temporal_upscale_scene.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace mtb_warp_comparison {
using Microsoft::WRL::ComPtr;
using namespace upscale_scene;

#define WARP_REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

namespace {
constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

struct Texture { ComPtr<ID3D12Resource> gpu, staging; D3D12_PLACED_SUBRESOURCE_FOOTPRINT at{}; };

bool make(ID3D12Device* d, DXGI_FORMAT format, UINT w, UINT h, bool output, Texture& t) {
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; desc.Width = w; desc.Height = h;
    desc.DepthOrArraySize = 1; desc.MipLevels = 1; desc.Format = format; desc.SampleDesc.Count = 1;
    if (output) desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (FAILED(d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, output ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : kRead,
                                          nullptr, IID_PPV_ARGS(t.gpu.ReleaseAndGetAddressOf())))) return false;
    UINT64 bytes = 0;
    d->GetCopyableFootprints(&desc, 0, 1, 0, &t.at, nullptr, nullptr, &bytes);
    heap.Type = output ? D3D12_HEAP_TYPE_READBACK : D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC b{};
    b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; b.Width = bytes; b.Height = 1; b.DepthOrArraySize = 1; b.MipLevels = 1;
    b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return SUCCEEDED(d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &b,
        output ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(t.staging.ReleaseAndGetAddressOf())));
}
void barrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x{}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, a, b};
    l->ResourceBarrier(1, &x);
}
// Copies between the texture and its staging buffer.
void copy(ID3D12GraphicsCommandList* l, const Texture& t, bool to_gpu) {
    const auto state = to_gpu ? kRead : D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    const auto during = to_gpu ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE;
    D3D12_TEXTURE_COPY_LOCATION g{}, s{};
    g.pResource = t.gpu.Get(); g.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    s.pResource = t.staging.Get(); s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; s.PlacedFootprint = t.at;
    barrier(l, t.gpu.Get(), state, during);
    l->CopyTextureRegion(to_gpu ? &g : &s, 0, 0, 0, to_gpu ? &s : &g, nullptr);
    barrier(l, t.gpu.Get(), during, state);
}
// `texel` is tightly packed; rows go to the aligned staging pitch.
bool fill(const Texture& t, const void* data, std::size_t texel, UINT w, UINT h) {
    void* raw = nullptr; const D3D12_RANGE none{0, 0};
    if (FAILED(t.staging->Map(0, &none, &raw))) return false;
    for (UINT y = 0; y < h; ++y)
        std::memcpy(static_cast<char*>(raw) + t.at.Offset + static_cast<std::size_t>(y) * t.at.Footprint.RowPitch,
                    static_cast<const char*>(data) + y * w * texel, w * texel);
    t.staging->Unmap(0, nullptr);
    return true;
}
struct Rgba { float r, g, b, a; };

// Runs `frames` frames on both sides and returns 0, or a failure code.
int compare(mtb::Dx12Device& d, mtb::Dx12Fence& fence, const std::vector<char>& code, const Scene& scene, int rw, int rh,
            int frames, bool hdr, bool reactive, const char* name, bool extras = false) {
    constexpr int ow = 160, oh = 112;
    const UINT w = static_cast<UINT>(rw), h = static_cast<UINT>(rh);
    mtb::Dx12TemporalUpscaler pass;
    WARP_REQUIRE(pass.start(d.device(), code.data(), code.size(), w, h, ow, oh), 10);
    Texture color, depth, motion, mask, output;
    WARP_REQUIRE(make(d.device(), DXGI_FORMAT_R32G32B32A32_FLOAT, w, h, false, color) && make(d.device(), DXGI_FORMAT_R32_FLOAT, w, h, false, depth) &&
            make(d.device(), DXGI_FORMAT_R32G32_FLOAT, w, h, false, motion) && make(d.device(), DXGI_FORMAT_R32_FLOAT, w, h, false, mask) &&
            make(d.device(), DXGI_FORMAT_R32G32B32A32_FLOAT, ow, oh, true, output), 11);
    Texture normals;
    WARP_REQUIRE(make(d.device(), DXGI_FORMAT_R16G16B16A16_SNORM, w, h, false, normals), 23);
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    WARP_REQUIRE(SUCCEEDED(d.device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
            SUCCEEDED(d.device()->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list))), 12);

    RenderedFrame f(rw, rh, ow, oh);
    TemporalUpscaler reference;
    UpscaleSettings settings{};
    settings.hdr = hdr;
    std::vector<float> mask_values(f.color.size());
    for (std::size_t i = 0; i < mask_values.size(); ++i) mask_values[i] = i % 7 == 0 ? 0.8f : 0.f;
    std::vector<Rgba> packed(f.color.size());
    std::vector<Rgb> expected;
    double worst = 0, total = 0;
    std::size_t outliers = 0, values = 0;
    for (int k = 0; k < frames; ++k) {
        f.render(scene, k);
        const float gain = hdr ? 6.f : 1.f;
        for (std::size_t i = 0; i < packed.size(); ++i) {
            auto& c = f.color[i];
            c = {c.r * gain, c.g * gain, c.b * gain};
            packed[i] = {c.r, c.g, c.b, 1.f};
        }
        auto in = f.inputs();
        if (reactive) in.reactive = mask_values.data();
        // `extras`: exposure changes every few frames and a band of normals turns.
        std::vector<Rgb> facing(f.color.size(), Rgb{0, 0, 1});
        std::vector<std::int16_t> facing_packed(f.color.size() * 4, 0);
        if (extras) {
            settings.exposure = k < 6 ? 1.f : k < 11 ? 0.5f : 3.f;
            for (std::size_t i = 0; i < facing.size(); ++i) {
                if (i % w < w / 3 && (k / 5) % 2) facing[i] = {1, 0, 0};
                facing_packed[i * 4] = static_cast<std::int16_t>(facing[i].r * 32767.f);
                facing_packed[i * 4 + 2] = static_cast<std::int16_t>(facing[i].b * 32767.f);
            }
            in.normal = facing.data();
        }
        WARP_REQUIRE(reference.upscale(in, settings, expected) == ResolveStatus::Ok, 13);
        WARP_REQUIRE(fill(normals, facing_packed.data(), 8, w, h), 24);
        copy(list.Get(), normals, true);

        WARP_REQUIRE(fill(color, packed.data(), sizeof(Rgba), w, h) && fill(depth, f.depth.data(), 4, w, h) &&
                fill(motion, f.motion.data(), 8, w, h) && fill(mask, mask_values.data(), 4, w, h), 14);
        for (const auto* t : {&color, &depth, &motion, &mask}) copy(list.Get(), *t, true);
        mtb::Dx12TemporalUpscaler::Frame frame{};
        frame.color = color.gpu.Get(); frame.depth = depth.gpu.Get(); frame.motion = motion.gpu.Get();
        frame.reactive = reactive ? mask.gpu.Get() : nullptr; frame.output = output.gpu.Get();
        frame.normal = extras ? normals.gpu.Get() : nullptr;
        frame.render_width = w; frame.render_height = h; frame.jitter = f.jitter;
        WARP_REQUIRE(pass.record(list.Get(), frame, settings), 15);
        copy(list.Get(), output, false);
        WARP_REQUIRE(SUCCEEDED(list->Close()), 16);
        ID3D12CommandList* lists[] = {list.Get()};
        d.queue()->ExecuteCommandLists(1, lists);
        WARP_REQUIRE(fence.wait_idle(d, 60000), 17);
        WARP_REQUIRE(SUCCEEDED(allocator->Reset()) && SUCCEEDED(list->Reset(allocator.Get(), nullptr)), 18);

        void* raw = nullptr;
        WARP_REQUIRE(SUCCEEDED(output.staging->Map(0, nullptr, &raw)), 19);
        for (int y = 0; y < oh; ++y) {
            const auto* row = reinterpret_cast<const Rgba*>(static_cast<const char*>(raw) + output.at.Offset +
                                                           static_cast<std::size_t>(y) * output.at.Footprint.RowPitch);
            for (int x = 0; x < ow; ++x) {
                const Rgb e = expected[static_cast<std::size_t>(y * ow + x)];
                const double error = (std::max)({std::fabs(e.r - row[x].r), std::fabs(e.g - row[x].g), std::fabs(e.b - row[x].b)}) / gain;
                worst = (std::max)(worst, error);
                total += error;
                if (!(error <= 2.0 / 255.0)) ++outliers;
                ++values;
            }
        }
        const D3D12_RANGE none{0, 0};
        output.staging->Unmap(0, &none);
    }
    WARP_REQUIRE(SUCCEEDED(d.health()), 20);
    const double mean = total / static_cast<double>(values);
    std::printf("%-14s mean difference %.6f, worst %.4f, %zu of %zu pixels over 2/255\n", name, mean, worst, outliers, values);
    // Half-float history can flip a hard accept/reject choice on a few pixels.
    WARP_REQUIRE(mean < 0.5 / 255.0, 21);
    WARP_REQUIRE(outliers * 1000 <= values, 22);
    return 0;
}
} // namespace

inline int run() {
    const auto& bytes=mtb::graphics::preview_bytecode(false);
    const std::vector<char> code(bytes.begin(),bytes.end());
    WARP_REQUIRE(!code.empty(), 2);
    mtb::Dx12Device d;
    WARP_REQUIRE(d.start_warp(), 3);
    mtb::Dx12Fence fence;
    WARP_REQUIRE(fence.start(d), 4);

    mtb::Dx12TemporalUpscaler refused;
    WARP_REQUIRE(!refused.start(d.device(), code.data(), code.size(), 200, 100, 100, 100), 5); // would shrink
    WARP_REQUIRE(!refused.active(), 6);
    WARP_REQUIRE(!refused.record(nullptr, {}, {}), 7);

    if (const int r = compare(d, fence, code, {Kind::Camera, 0, 0}, 80, 56, 24, false, false, "still 2x")) return r;
    if (const int r = compare(d, fence, code, {Kind::Camera, 1.37f, 0.43f}, 107, 75, 16, false, false, "pan 1.5x")) return r;
    if (const int r = compare(d, fence, code, {Kind::Object, 2.1f, 0.3f}, 53, 37, 16, false, true, "object 3x")) return r;
    if (const int r = compare(d, fence, code, {Kind::Lighting, 0, 0, 8}, 80, 56, 16, true, false, "HDR lighting")) return r;
    if (const int r = compare(d, fence, code, {Kind::Camera, 0.9f, 0.2f}, 80, 56, 16, true, false, "HDR exp+normals", true)) return r;
    return 0;
}
#undef WARP_REQUIRE
}
