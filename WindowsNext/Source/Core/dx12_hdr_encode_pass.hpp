#pragma once
// HDR10 encode pass on the GPU: the shader twin of hdr::encode_pixel
// (Core/hdr_output.hpp), drawn as one full-screen triangle into an
// R10G10B10A2_UNORM target (a 10-bit back buffer from Dx12Viewport, or an
// offscreen texture).
//
// Inputs at output size unless linear scene scaling is explicitly enabled:
//   scene: linear Rec.709, 1.0 = paper white, R16G16B16A16_FLOAT or
//          R32G32B32A32_FLOAT
//   hud:   optional, premultiplied, same formats
// Per pixel, in the CPU reference's order: sanitize (NaN and negatives to 0,
// +inf to the largest float), roll-off to the display peak scaled by the max
// channel (hue kept), Rec.709 to Rec.2020, HUD composited in linear light,
// clamp to [0, peak], ST 2084 PQ. The roll-off is applied as
// (channel / max) * roll_off(max * paper_white) so a huge or infinite input
// cannot overflow to inf * 0 in float.
//
// The caller owns every resource and the descriptor heap, keeps them alive
// until the command list's fence completes, and has the inputs in
// PIXEL_SHADER_RESOURCE and the output in RENDER_TARGET. The heap must hold
// the scene SRV at srv_table and the HUD SRV in the next slot (when there is
// no HUD, any valid SRV there; it is not read). Setting the swap chain's
// colour space to PQ stays with hdr::apply_color_space and the decision of
// hdr_display_policy.hpp. WARP and CI verify the arithmetic only.

#include "hdr_output.hpp"

#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <climits>

namespace mtb::hdr {

class Dx12HdrEncodePass {
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso_;

    static bool size_matches(const D3D12_RESOURCE_DESC& a, const D3D12_RESOURCE_DESC& b) noexcept {
        return a.Width == b.Width && a.Height == b.Height;
    }
    static bool texture2d(const D3D12_RESOURCE_DESC& d) noexcept {
        return d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.DepthOrArraySize == 1 &&
               d.SampleDesc.Count == 1 && d.Width > 0 && d.Height > 0 && d.Width <= 16384 && d.Height <= 16384;
    }

public:
    static constexpr DXGI_FORMAT kOutputFormat = DXGI_FORMAT_R10G10B10A2_UNORM;
    static bool input_format_ok(DXGI_FORMAT f) noexcept {
        return f == DXGI_FORMAT_R16G16B16A16_FLOAT || f == DXGI_FORMAT_R32G32B32A32_FLOAT;
    }

    bool start(ID3D12Device* device) {
        if (!device || pso_) return false;
        static const char shader[] = R"(
Texture2D<float4> scene_tex : register(t0);
Texture2D<float4> hud_tex : register(t1);
cbuffer Settings : register(b0) { float paper_white; float hud_nits; float peak; float knee; uint has_hud; float inv_width; float inv_height; };
SamplerState linear_clamp : register(s0);
static const float FMAX = 3.402823466e38;
static const float M1 = 2610.0 / 16384.0;
static const float M2 = 2523.0 / 4096.0 * 128.0;
static const float C1 = 3424.0 / 4096.0;
static const float C2 = 2413.0 / 4096.0 * 32.0;
static const float C3 = 2392.0 / 4096.0 * 32.0;
float4 vs(uint id : SV_VertexID) : SV_POSITION {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
float san(float v) { return v > 0 ? min(v, FMAX) : 0; }        // NaN and <= 0 -> 0
float san_hud(float v) { return v > 0 ? min(v, FMAX * 0.25) : 0; } // stays finite through the matrix
float roll_off(float n) {
    if (!(n > 0)) return 0;
    float k = knee * peak;
    if (n <= k) return n;
    float range = peak - k;
    float x = n - k;
    return k + range * (1.0 - range / (x + range));
}
float pq(float nits) {
    if (!(nits > 0)) return 0;
    float p = pow(min(nits / 10000.0, 1.0), M1);
    return pow((C1 + C2 * p) / (1.0 + C3 * p), M2);
}
float3 to2020(float3 c) {
    return float3(0.627404 * c.r + 0.329283 * c.g + 0.043313 * c.b,
                  0.069097 * c.r + 0.919540 * c.g + 0.011362 * c.b,
                  0.016391 * c.r + 0.088013 * c.g + 0.895595 * c.b);
}
float4 ps(float4 pos : SV_POSITION) : SV_TARGET {
    int3 xy = int3(int2(pos.xy), 0);
    float4 s;
    if (inv_width > 0) s = scene_tex.SampleLevel(linear_clamp, pos.xy * float2(inv_width, inv_height), 0);
    else s = scene_tex.Load(xy);
    float3 lin = float3(san(s.r), san(s.g), san(s.b));
    float m = max(lin.r, max(lin.g, lin.b));
    float3 nits = 0;
    if (m > 0) nits = (lin / m) * roll_off(m * paper_white);
    float3 sc = to2020(nits);
    float a = 0;
    float3 hc = 0;
    if (has_hud != 0) {
        float4 h = hud_tex.Load(xy);
        a = abs(h.a) <= FMAX ? saturate(h.a) : 0;                  // NaN and inf -> 0
        hc = to2020(float3(san_hud(h.r), san_hud(h.g), san_hud(h.b)));
    }
    float3 n = clamp(sc * (1.0 - a) + hc * hud_nits, 0.0, peak);
    return float4(pq(n.r), pq(n.g), pq(n.b), 1.0);
}
)";
        Microsoft::WRL::ComPtr<ID3DBlob> vs, ps, blob;
        const UINT flags = D3DCOMPILE_IEEE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
        if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "hdr_encode", nullptr, nullptr, "vs", "vs_5_0", flags, 0,
                              vs.GetAddressOf(), nullptr)) ||
            FAILED(D3DCompile(shader, sizeof(shader) - 1, "hdr_encode", nullptr, nullptr, "ps", "ps_5_0", flags, 0,
                              ps.GetAddressOf(), nullptr)))
            return false;
        D3D12_DESCRIPTOR_RANGE range{};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = 2;
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable = {1, &range};
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants = {0, 0, 7};
        params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.MaxAnisotropy = 1;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd{2, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, blob.GetAddressOf(), nullptr)) ||
            FAILED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                               IID_PPV_ARGS(root.GetAddressOf()))))
            return false;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature = root.Get();
        p.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        p.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        p.SampleMask = UINT_MAX;
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable = TRUE;
        p.BlendState.RenderTarget[0].LogicOp = D3D12_LOGIC_OP_NOOP;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthEnable = FALSE;
        p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets = 1;
        p.RTVFormats[0] = kOutputFormat;
        p.SampleDesc.Count = 1;
        if (FAILED(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(pso.GetAddressOf())))) return false;
        root_ = root;
        pso_ = pso;
        return true;
    }

    bool ready() const noexcept { return pso_.Get() != nullptr; }

    // Records the pass; returns false, recording nothing, when anything does not fit.
    bool record(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* srv_heap, D3D12_GPU_DESCRIPTOR_HANDLE srv_table,
                D3D12_CPU_DESCRIPTOR_HANDLE rtv, ID3D12Resource* scene, ID3D12Resource* hud, ID3D12Resource* output,
                const OutputSettings& s, bool scale_scene = false) const {
        if (!ready() || !list || !srv_heap || !srv_table.ptr || !rtv.ptr || !scene || !output || !valid(s))
            return false;
        const D3D12_RESOURCE_DESC sd = scene->GetDesc(), od = output->GetDesc();
        if (!texture2d(sd) || !texture2d(od) || !input_format_ok(sd.Format) || od.Format != kOutputFormat ||
            !(od.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) || sd.Width > od.Width || sd.Height > od.Height ||
            (!scale_scene && !size_matches(sd, od)))
            return false;
        if (hud) {
            const D3D12_RESOURCE_DESC hd = hud->GetDesc();
            if (!texture2d(hd) || !input_format_ok(hd.Format) || !size_matches(hd, od)) return false;
        }
        const D3D12_DESCRIPTOR_HEAP_DESC heap = srv_heap->GetDesc();
        if (heap.Type != D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV || !(heap.Flags & D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE))
            return false;
        struct {
            float paper_white, hud_nits, peak, knee;
            UINT has_hud;
            float inv_width, inv_height;
        } constants{s.paper_white_nits, s.hud_nits, s.display_peak_nits, s.knee, hud ? 1u : 0u,
                    size_matches(sd, od) ? 0.f : 1.f / float(od.Width), 1.f / float(od.Height)};
        list->SetGraphicsRootSignature(root_.Get());
        list->SetPipelineState(pso_.Get());
        ID3D12DescriptorHeap* heaps[] = {srv_heap};
        list->SetDescriptorHeaps(1, heaps);
        list->SetGraphicsRootDescriptorTable(0, srv_table);
        list->SetGraphicsRoot32BitConstants(1, 7, &constants, 0);
        const D3D12_VIEWPORT viewport{0, 0, float(od.Width), float(od.Height), 0, 1};
        const D3D12_RECT scissor{0, 0, LONG(od.Width), LONG(od.Height)};
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        list->DrawInstanced(3, 1, 0, 0);
        return true;
    }

    // Only after the fence of every list that recorded this pass has completed.
    void reset_after_fence() noexcept {
        pso_.Reset();
        root_.Reset();
    }
};

} // namespace mtb::hdr
