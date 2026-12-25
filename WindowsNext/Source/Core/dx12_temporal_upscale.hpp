#pragma once
// DirectX 12 pass for the MTB LSR temporal upscaler
// (Shaders/lsr_temporal_upscale.hlsl, compiled to lsr_temporal_upscale.cso).
// The algorithm and conventions are in lsr_temporal_upscale.hpp.
//
// The pass owns its history, the previous depth and its descriptors. record()
// writes one dispatch into the caller's command list. It restarts history by
// itself on the first frame and when the HDR setting changes.
//
// Caller contract:
//  * color, depth, motion and reactive are at render resolution and in
//    NON_PIXEL_SHADER_RESOURCE; depth is R32_FLOAT linear view depth. depth is
//    copied, so it returns to that state before the list ends.
//  * normal (optional) is R16G16B16A16_SNORM world-space unit normals at
//    render resolution, same state rules as depth (it is copied too).
//  * output is at output resolution, in UNORDERED_ACCESS, created with
//    ALLOW_UNORDERED_ACCESS in a typed-store format.
//  * Lists are executed in the order they were recorded. If one is dropped,
//    call invalidate().
//  * At most kFramesInFlight recorded frames may be unfinished on the GPU, and
//    the pass outlives them (wait on a fence, or retire it through
//    gpu_fence_retirement.hpp).

#include "lsr_temporal_upscale.hpp"

#include <d3d12.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>

namespace mtb {

class Dx12TemporalUpscaler {
public:
    static constexpr UINT kFramesInFlight = 3;

    struct Frame {
        ID3D12Resource* color{nullptr};
        ID3D12Resource* depth{nullptr};
        ID3D12Resource* motion{nullptr};
        ID3D12Resource* reactive{nullptr}; // optional
        ID3D12Resource* output{nullptr};
        ID3D12Resource* normal{nullptr};   // optional
        UINT render_width{0};              // may change per frame, up to the maximum
        UINT render_height{0};
        lsr::temporal::Jitter2 jitter{};
        bool reset{false};
    };

    [[nodiscard]] bool start(ID3D12Device* device, const void* code, std::size_t size, UINT max_render_width,
                             UINT max_render_height, UINT output_width, UINT output_height, bool inline_rays=false) {
        stop();
        if (!device || !code || !size || output_width > 16384 || output_height > 16384 ||
            !lsr::temporal::valid_upscale_sizes(static_cast<int>(max_render_width), static_cast<int>(max_render_height),
                                                static_cast<int>(output_width), static_cast<int>(output_height)))
            return false;
        max_rw_ = max_render_width; max_rh_ = max_render_height;
        ow_ = output_width; oh_ = output_height;
        rays_=inline_rays;
        if (!create_pipeline(device, code, size) || !create_resources(device)) { stop(); return false; }
        device_ = device;
        return true;
    }

    // Refuses (and records nothing) when an input breaks the contract.
    [[nodiscard]] bool record(ID3D12GraphicsCommandList* list, const Frame& f, const lsr::temporal::UpscaleSettings& s, D3D12_GPU_VIRTUAL_ADDRESS tlas=0) {
        using namespace lsr::temporal;
        if (!list || !device_ || (rays_ && !tlas) || !valid_settings(s) || !valid_jitter(f.jitter) || !f.render_width || !f.render_height ||
            f.render_width > max_rw_ || f.render_height > max_rh_ ||
            !fits(f.color, f.render_width, f.render_height) || !fits(f.depth, f.render_width, f.render_height) ||
            !fits(f.motion, f.render_width, f.render_height) ||
            (f.reactive && !fits(f.reactive, f.render_width, f.render_height)) || !fits(f.output, ow_, oh_) ||
            f.depth->GetDesc().Format != DXGI_FORMAT_R32_FLOAT ||
            (f.normal && (!fits(f.normal, f.render_width, f.render_height) ||
                          f.normal->GetDesc().Format != DXGI_FORMAT_R16G16B16A16_SNORM)) ||
            !(f.output->GetDesc().Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))
            return false;

        const UINT read = current_, write = 1u - current_;
        const bool reset = f.reset || !has_history_ || hdr_ != s.hdr;

        // One descriptor block per frame in flight.
        const UINT block = slot_ * kDescriptors;
        slot_ = (slot_ + 1u) % kFramesInFlight;
        srv(f.color, block + 0);
        srv(f.depth, block + 1);
        srv(f.motion, block + 2);
        srv(f.reactive, block + 3);
        srv(history_[read].Get(), block + 4);
        srv(previous_depth_.Get(), block + 5);
        srv(f.normal, block + 6);
        srv(previous_normal_.Get(), block + 7);
        device_->CreateUnorderedAccessView(history_[write].Get(), nullptr, nullptr, cpu(block + kSrvs));
        device_->CreateUnorderedAccessView(f.output, nullptr, nullptr, cpu(block + kSrvs + 1));

        Constants c{};
        c.render[0] = f.render_width; c.render[1] = f.render_height;
        c.output[0] = ow_; c.output[1] = oh_;
        c.previous_render[0] = reset ? f.render_width : previous_rw_;
        c.previous_render[1] = reset ? f.render_height : previous_rh_;
        c.jitter[0] = f.jitter.x; c.jitter[1] = f.jitter.y;
        c.previous_jitter[0] = previous_jitter_.x; c.previous_jitter[1] = previous_jitter_.y;
        c.max_weight_static = s.max_weight_static; c.max_weight_moving = s.max_weight_moving;
        c.gamma_static = s.gamma_static; c.gamma_moving = s.gamma_moving;
        c.depth_tolerance = s.depth_tolerance;
        c.flags = (reset ? 1u : 0u) | (s.hdr ? 2u : 0u) | (f.reactive ? 4u : 0u) | (f.normal ? 8u : 0u) |
                  (f.normal && has_normals_ && !reset ? 16u : 0u);
        c.exposure = s.exposure;
        c.exposure_ratio = reset ? 1.f : s.exposure / previous_exposure_;
        c.normal_tolerance = s.normal_tolerance;

        transition(list, history_[write].Get(), kRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* heaps[] = {heap_.Get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetComputeRootSignature(root_.Get());
        list->SetPipelineState(pipeline_.Get());
        list->SetComputeRootDescriptorTable(0, gpu(block));
        list->SetComputeRoot32BitConstants(1, sizeof(Constants) / 4, &c, 0);
        if(rays_) list->SetComputeRootShaderResourceView(2,tlas);
        list->Dispatch((ow_ + 7) / 8, (oh_ + 7) / 8, 1);
        transition(list, history_[write].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, kRead);

        // Keep this frame's depth for the next disocclusion test.
        transition(list, f.depth, kRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
        transition(list, previous_depth_.Get(), kRead, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION to{}, from{};
        to.pResource = previous_depth_.Get();
        to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        from.pResource = f.depth;
        from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        const D3D12_BOX box{0, 0, 0, f.render_width, f.render_height, 1};
        list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
        transition(list, previous_depth_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, kRead);
        transition(list, f.depth, D3D12_RESOURCE_STATE_COPY_SOURCE, kRead);
        if (f.normal) {
            transition(list, f.normal, kRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
            transition(list, previous_normal_.Get(), kRead, D3D12_RESOURCE_STATE_COPY_DEST);
            to.pResource = previous_normal_.Get();
            from.pResource = f.normal;
            list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
            transition(list, previous_normal_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, kRead);
            transition(list, f.normal, D3D12_RESOURCE_STATE_COPY_SOURCE, kRead);
        }
        has_normals_ = f.normal != nullptr;
        previous_exposure_ = s.exposure;

        current_ = write;
        previous_jitter_ = f.jitter;
        previous_rw_ = f.render_width; previous_rh_ = f.render_height;
        hdr_ = s.hdr;
        has_history_ = true;
        return true;
    }

    void invalidate() noexcept { has_history_ = false; }
    // GPU memory of the textures this pass owns, for the caller's memory ledger.
    [[nodiscard]] std::uint64_t allocation_bytes() const noexcept { return bytes_; }
    [[nodiscard]] bool active() const noexcept { return device_ != nullptr; }
    void stop() noexcept {
        device_.Reset(); root_.Reset(); pipeline_.Reset(); heap_.Reset(); previous_depth_.Reset();
        for (auto& h : history_) h.Reset();
        previous_normal_.Reset();
        bytes_ = 0; has_normals_ = false; previous_exposure_ = 1.f;
        current_ = 0; slot_ = 0; has_history_ = false; hdr_ = false;
        previous_jitter_ = {}; previous_rw_ = previous_rh_ = 0;
    }

private:
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;
    static constexpr UINT kSrvs = 8, kUavs = 2, kDescriptors = kSrvs + kUavs;
    static constexpr D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

    // Laid out as cbuffer UpscaleConstants.
    struct Constants {
        std::uint32_t render[2], output[2], previous_render[2];
        float jitter[2], previous_jitter[2];
        float max_weight_static, max_weight_moving, gamma_static, gamma_moving, depth_tolerance;
        std::uint32_t flags;
        float exposure, exposure_ratio, normal_tolerance;
    };
    static_assert(sizeof(Constants) == 76);

    static bool fits(ID3D12Resource* r, UINT w, UINT h) {
        if (!r) return false;
        const auto d = r->GetDesc();
        return d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.Width >= w && d.Height >= h && d.SampleDesc.Count == 1;
    }
    static void transition(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES before,
                           D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
        list->ResourceBarrier(1, &b);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE cpu(UINT i) const {
        auto h = heap_->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(i) * stride_;
        return h;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE gpu(UINT i) const {
        auto h = heap_->GetGPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<UINT64>(i) * stride_;
        return h;
    }
    void srv(ID3D12Resource* r, UINT i) const {
        D3D12_SHADER_RESOURCE_VIEW_DESC v{};
        v.Format = r ? r->GetDesc().Format : DXGI_FORMAT_R8_UNORM; // null view reads zero
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        v.Texture2D.MipLevels = 1;
        device_->CreateShaderResourceView(r, &v, cpu(i));
    }

    bool create_pipeline(ID3D12Device* device, const void* code, std::size_t size) {
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[0].NumDescriptors = kSrvs;
        ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        ranges[1].NumDescriptors = kUavs;
        ranges[1].OffsetInDescriptorsFromTableStart = kSrvs;
        D3D12_ROOT_PARAMETER params[3]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable.NumDescriptorRanges = 2;
        params[0].DescriptorTable.pDescriptorRanges = ranges;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants.Num32BitValues = sizeof(Constants) / 4;
        D3D12_ROOT_SIGNATURE_DESC desc{};
        params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[2].Descriptor.ShaderRegister=8;
        desc.NumParameters = rays_ ? 3 : 2;
        desc.pParameters = params;
        ComPtr<ID3DBlob> blob, error;
        if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error)) ||
            FAILED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_))))
            return false;
        D3D12_COMPUTE_PIPELINE_STATE_DESC p{};
        p.pRootSignature = root_.Get();
        p.CS = {code, size};
        return SUCCEEDED(device->CreateComputePipelineState(&p, IID_PPV_ARGS(&pipeline_)));
    }
    bool create_resources(ID3D12Device* device) {
        // Half floats: enough for the blend, half the bandwidth of full floats.
        const auto texture = [&](DXGI_FORMAT format, UINT w, UINT h, D3D12_RESOURCE_FLAGS flags, ComPtr<ID3D12Resource>& out) {
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC d{};
            d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1;
            d.Format = format; d.SampleDesc.Count = 1; d.Flags = flags;
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, kRead, nullptr, IID_PPV_ARGS(&out))))
                return false;
            bytes_ += device->GetResourceAllocationInfo(0, 1, &d).SizeInBytes;
            return true;
        };
        for (auto& h : history_)
            if (!texture(DXGI_FORMAT_R16G16B16A16_FLOAT, ow_, oh_, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, h)) return false;
        if (!texture(DXGI_FORMAT_R32_FLOAT, max_rw_, max_rh_, D3D12_RESOURCE_FLAG_NONE, previous_depth_)) return false;
        if (!texture(DXGI_FORMAT_R16G16B16A16_SNORM, max_rw_, max_rh_, D3D12_RESOURCE_FLAG_NONE, previous_normal_)) return false;
        D3D12_DESCRIPTOR_HEAP_DESC h{};
        h.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        h.NumDescriptors = kDescriptors * kFramesInFlight;
        h.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        stride_ = device->GetDescriptorHandleIncrementSize(h.Type);
        return SUCCEEDED(device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&heap_)));
    }

    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pipeline_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    ComPtr<ID3D12Resource> history_[2];
    ComPtr<ID3D12Resource> previous_depth_;
    ComPtr<ID3D12Resource> previous_normal_;
    std::uint64_t bytes_{0};
    float previous_exposure_{1.f};
    bool rays_{false};
    bool has_normals_{false};
    UINT stride_{0}, max_rw_{0}, max_rh_{0}, ow_{0}, oh_{0}, current_{0}, slot_{0}, previous_rw_{0}, previous_rh_{0};
    lsr::temporal::Jitter2 previous_jitter_{};
    bool has_history_{false}, hdr_{false};
};

} // namespace mtb
