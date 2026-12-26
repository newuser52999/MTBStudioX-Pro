#pragma once
// HDR scene frame: a linear R16G16B16A16_FLOAT scene target that a frame is
// drawn into, then encoded to HDR10 PQ by Dx12HdrEncodePass into a 10-bit
// back buffer (Dx12Viewport started with R10G10B10A2_UNORM) or an offscreen
// R10G10B10A2_UNORM texture.
//
// One record() call per frame, inside the command list that also owns the
// output in RENDER_TARGET (Dx12Viewport::clear_frame's recorder):
//   scene PIXEL_SHADER_RESOURCE -> RENDER_TARGET, cleared to the preview's
//   background in linear light, the caller's scene recorder draws with the
//   scene RTV bound, scene -> PIXEL_SHADER_RESOURCE, encode pass into the
//   output. Everything is checked before the first command is recorded, so a
//   refused frame records nothing.
//
// Pipelines that draw inside the scene recorder must be built for
// kSceneFormat, not the back buffer's format.
//
// Lifetime: the scene target and heaps are referenced by recorded lists, so
// resize() and stop() are only for after the fence of every list that
// recorded a frame has completed (Dx12Viewport waits idle after each frame
// and before its own resize). Setting the swap chain's PQ colour space stays
// with hdr::apply_color_space and the decision of hdr_display_policy.hpp.
// WARP and CI verify the arithmetic and the state flow, not AMD hardware or
// an HDR display.

#include "dx12_hdr_encode_pass.hpp"

#include <cmath>
#include <functional>

namespace mtb::hdr {

class Dx12HdrSceneFrame {
public:
    static constexpr DXGI_FORMAT kSceneFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    static constexpr UINT kMaxSide = 16384;
    using SceneRecorder = std::function<bool(ID3D12GraphicsCommandList*, D3D12_CPU_DESCRIPTOR_HANDLE scene_rtv)>;

    // The SDR preview clears to sRGB (0.04, 0.07, 0.12); the scene clears to
    // the same colour in linear light, so paper white shows it unchanged.
    static float srgb_to_linear(float c) noexcept {
        return c <= 0.04045f ? c / 12.92f : float(std::pow((double(c) + 0.055) / 1.055, 2.4));
    }

    bool start(ID3D12Device* device, UINT width, UINT height) {
        if (!device || ready() || !size_ok(width, height)) return false;
        D3D12_DESCRIPTOR_HEAP_DESC rh{};
        rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rh.NumDescriptors = 1;
        D3D12_DESCRIPTOR_HEAP_DESC sh{};
        sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        sh.NumDescriptors = 2; // scene, and the HUD slot the encode pass expects (not read: no HUD here)
        sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtv, srv;
        if (FAILED(device->CreateDescriptorHeap(&rh, IID_PPV_ARGS(rtv.GetAddressOf()))) ||
            FAILED(device->CreateDescriptorHeap(&sh, IID_PPV_ARGS(srv.GetAddressOf()))))
            return false;
        Dx12HdrEncodePass pass;
        if (!pass.start(device)) return false;
        rtv_ = rtv;
        srv_ = srv;
        srv_stride_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        if (!create_target(device, width, height)) {
            pass.reset_after_fence();
            rtv_.Reset();
            srv_.Reset();
            return false;
        }
        pass_ = std::move(pass);
        return true;
    }

    // Only after the fence of every list that recorded a frame has completed.
    // Preserve the current target and descriptors on failed budgeted resizes.
    bool try_resize_after_fence(ID3D12Device* device, UINT w, UINT h) {
        return ready() && device && size_ok(w,h) && create_target(device,w,h);
    }
    // A failed resize leaves the frame stopped.
    bool resize(ID3D12Device* device, UINT width, UINT height) {
        if (!ready() || !device || !size_ok(width, height)) return false;
        if (width == width_ && height == height_) return true;
        scene_.Reset();
        if (create_target(device, width, height)) return true;
        stop();
        return false;
    }

    // Records one frame; returns false, recording nothing, when the output,
    // settings or this frame do not fit. A scene recorder that returns false
    // fails the frame after its commands were recorded: the caller drops the
    // list (Dx12Viewport closes it and does not execute it).
    bool record(ID3D12GraphicsCommandList* list, ID3D12Resource* output, D3D12_CPU_DESCRIPTOR_HANDLE output_rtv,
                const OutputSettings& settings, const SceneRecorder& draw_scene = {}, bool scale_scene = false,
                const std::function<bool(const Dx12HdrEncodePass&)>& resolve = {}) const {
        if (!ready() || !list || !output || !output_rtv.ptr || !valid(settings)) return false;
        const D3D12_RESOURCE_DESC od = output->GetDesc();
        if (od.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || od.Format != Dx12HdrEncodePass::kOutputFormat ||
            !(od.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) || od.Width > kMaxSide || od.Height > kMaxSide ||
            od.Width < width_ || od.Height < height_ ||
            (!scale_scene && (od.Width != width_ || od.Height != height_)) ||
            od.DepthOrArraySize != 1 || od.SampleDesc.Count != 1)
            return false;
        const auto scene_rtv = rtv_->GetCPUDescriptorHandleForHeapStart();
        transition(list, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        list->ClearRenderTargetView(scene_rtv, clear_, 0, nullptr);
        const D3D12_VIEWPORT viewport{0, 0, float(width_), float(height_), 0, 1};
        const D3D12_RECT scissor{0, 0, LONG(width_), LONG(height_)};
        list->OMSetRenderTargets(1, &scene_rtv, FALSE, nullptr);
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        if (draw_scene && !draw_scene(list, scene_rtv)) return false;
        transition(list, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        if (resolve) return resolve(pass_);
        return pass_.record(list, srv_.Get(), srv_->GetGPUDescriptorHandleForHeapStart(), output_rtv, scene_.Get(),
                            nullptr, output, settings, scale_scene);
    }

    // Only after the fence of every list that recorded a frame has completed.
    void stop() noexcept {
        pass_.reset_after_fence();
        scene_.Reset();
        srv_.Reset();
        rtv_.Reset();
        width_ = height_ = 0;
    }

    bool ready() const noexcept { return pass_.ready() && scene_ && rtv_ && srv_; }
    UINT width() const noexcept { return width_; }
    UINT height() const noexcept { return height_; }
    ID3D12Resource* scene() const noexcept { return scene_.Get(); }
    const float* clear_color() const noexcept { return clear_; }

private:
    Dx12HdrEncodePass pass_;
    Microsoft::WRL::ComPtr<ID3D12Resource> scene_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtv_, srv_;
    UINT srv_stride_ = 0, width_ = 0, height_ = 0;
    float clear_[4] = {srgb_to_linear(0.04f), srgb_to_linear(0.07f), srgb_to_linear(0.12f), 1.0f};

    static bool size_ok(UINT w, UINT h) noexcept { return w && h && w <= kMaxSide && h <= kMaxSide; }

public:
    static D3D12_RESOURCE_DESC target_desc(UINT width, UINT height) {
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        rd.Width = width;
        rd.Height = height;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.Format = kSceneFormat;
        rd.SampleDesc.Count = 1;
        rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        return rd;
    }
private:
    bool create_target(ID3D12Device* device, UINT width, UINT height) {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        const auto rd = target_desc(width, height);
        D3D12_CLEAR_VALUE cv{};
        cv.Format = kSceneFormat;
        for (int i = 0; i < 4; ++i) cv.Color[i] = clear_[i];
        Microsoft::WRL::ComPtr<ID3D12Resource> scene;
        // Created in PIXEL_SHADER_RESOURCE: every frame starts and ends there.
        if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                                   D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &cv,
                                                   IID_PPV_ARGS(scene.GetAddressOf()))))
            return false;
        device->CreateRenderTargetView(scene.Get(), nullptr, rtv_->GetCPUDescriptorHandleForHeapStart());
        auto h = srv_->GetCPUDescriptorHandleForHeapStart();
        device->CreateShaderResourceView(scene.Get(), nullptr, h);
        h.ptr += srv_stride_;
        device->CreateShaderResourceView(scene.Get(), nullptr, h); // HUD slot: valid, not read
        scene_ = scene;
        width_ = width;
        height_ = height;
        return true;
    }

    void transition(ID3D12GraphicsCommandList* list, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) const {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = scene_.Get();
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
        list->ResourceBarrier(1, &b);
    }
};

} // namespace mtb::hdr
