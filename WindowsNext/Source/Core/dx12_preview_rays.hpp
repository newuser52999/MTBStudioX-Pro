#pragma once
#include "dx12_viewport.hpp"
#include "dx12_preview_shader.hpp"
#include "preview_target_budget.hpp"
#include "sprite_vertex_batch.hpp"
#include <array>
#include <cstring>
#include <optional>
#include <memory>
namespace mtb::graphics {
using PreviewResource = Microsoft::WRL::ComPtr<ID3D12Resource>;
using PreviewBudget = PreviewTargetBudget<PreviewResource>;
using PreviewTicket = std::optional<gpu::UmaTicket>;
inline bool admit_preview(Dx12Device& device, PreviewBudget* budget, PreviewTicket& ticket,
                          const char* tag, const D3D12_RESOURCE_DESC* desc, size_t count) {
    uint64_t total=0;
    for(size_t i=0;i<count;++i) {
        const auto size=device.device()->GetResourceAllocationInfo(0,1,desc+i).SizeInBytes;
        if(!size || size==UINT64_MAX || size>UINT64_MAX-total)return false;
        total+=size;
    }
    if(!budget)return true; // discrete adapters and offline WARP
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if(!device.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,info) || info.CurrentUsage>=info.Budget)return false;
    auto snap=memory::query_host_uma_snapshot(memory::kDefaultHx470PhysicalBytes,memory::kDefaultOsReservedBytes,true);
    snap.live_gpu_budget_bytes=info.Budget-info.CurrentUsage;
    return budget->reserve_group(snap,total,tag,ticket);
}

#ifdef MTB_PREVIEW_DXR
// Orthographic quad proxies. One BLAS, one identity instance. The viewport
// waits before each new upload so the same storage can be reused each frame.
class PreviewRays {
    struct Point {float x,y,z;};
    enum { Vertices, Instance, Bottom, Top, Scratch, Count };
    std::array<PreviewResource,Count> buffers_;
    UINT capacity_=0;
    static D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS inputs(bool top) {
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
        in.Type=top?D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL:
                    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
        in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
        in.NumDescs=1;in.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;
        return in;
    }
    static D3D12_RAYTRACING_GEOMETRY_DESC triangles(UINT count) {
        D3D12_RAYTRACING_GEOMETRY_DESC g{};
        g.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        g.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        g.Triangles.VertexCount=count;
        g.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        g.Triangles.VertexBuffer.StrideInBytes=sizeof(Point);
        return g;
    }
public:
    static bool supported(ID3D12Device* d) {
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
        D3D12_FEATURE_DATA_SHADER_MODEL shader{D3D_SHADER_MODEL_6_5};
        return SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&options,sizeof(options))) &&
            options.RaytracingTier>=D3D12_RAYTRACING_TIER_1_1 &&
            SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&shader,sizeof(shader))) &&
            shader.HighestShaderModel>=D3D_SHADER_MODEL_6_5;
    }
    bool start(Dx12Device& device,PreviewBudget* budget,PreviewTicket& ticket,UINT capacity) {
        Microsoft::WRL::ComPtr<ID3D12Device5> d;
        if(!capacity || capacity>600000 || FAILED(device.device()->QueryInterface(IID_PPV_ARGS(&d))))return false;
        auto geometry=triangles(capacity);
        auto bottom=inputs(false),top=inputs(true);bottom.pGeometryDescs=&geometry;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO b{},t{};
        d->GetRaytracingAccelerationStructurePrebuildInfo(&bottom,&b);
        d->GetRaytracingAccelerationStructurePrebuildInfo(&top,&t);
        const UINT64 sizes[]={sizeof(Point)*capacity,sizeof(D3D12_RAYTRACING_INSTANCE_DESC),
            b.ResultDataMaxSizeInBytes,t.ResultDataMaxSizeInBytes,(std::max)(b.ScratchDataSizeInBytes,t.ScratchDataSizeInBytes)};
        D3D12_RESOURCE_DESC desc[Count]{};
        for(int i=0;i<Count;++i) {
            if(!sizes[i])return false;
            auto& r=desc[i];r.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            r.Width=sizes[i];r.Height=r.DepthOrArraySize=r.MipLevels=r.SampleDesc.Count=1;
            r.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if(i>=Bottom)r.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        }
        if(!admit_preview(device,budget,ticket,"DXR preview",desc,Count))return false;
        for(int i=0;i<Count;++i) {
            D3D12_HEAP_PROPERTIES heap{};heap.Type=i<Bottom?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_DEFAULT;
            auto state=i<Bottom?D3D12_RESOURCE_STATE_GENERIC_READ:i==Scratch?
                D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
            if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc[i],state,nullptr,
                                                IID_PPV_ARGS(&buffers_[i]))))return false;
        }
        D3D12_RAYTRACING_INSTANCE_DESC instance{};
        instance.Transform[0][0]=instance.Transform[1][1]=instance.Transform[2][2]=1.f;
        instance.InstanceMask=255;
        instance.AccelerationStructure=buffers_[Bottom]->GetGPUVirtualAddress();
        void* data=nullptr;D3D12_RANGE read{};
        if(FAILED(buffers_[Instance]->Map(0,&read,&data)))return false;
        std::memcpy(data,&instance,sizeof(instance));buffers_[Instance]->Unmap(0,nullptr);
        capacity_=capacity;
        return true;
    }
    D3D12_GPU_VIRTUAL_ADDRESS record(ID3D12GraphicsCommandList* list,const sprites::VertexBatch& batch) {
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList4> cmd;
        const auto n=batch.vertices.size();
        if(!n || n%6 || n>capacity_ || FAILED(list->QueryInterface(IID_PPV_ARGS(&cmd))))return 0;
        for(const auto& v:batch.vertices)if(!std::isfinite(v.x)||!std::isfinite(v.y))return 0;
        void* data=nullptr;D3D12_RANGE read{};
        if(FAILED(buffers_[Vertices]->Map(0,&read,&data)))return 0;
        auto* dst=static_cast<Point*>(data);
        for(size_t i=0;i<n;++i)dst[i]={batch.vertices[i].x,batch.vertices[i].y,float(n/6-i/6)};
        buffers_[Vertices]->Unmap(0,nullptr);
        auto geometry=triangles(UINT(n));geometry.Triangles.VertexBuffer.StartAddress=buffers_[Vertices]->GetGPUVirtualAddress();
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
        build.ScratchAccelerationStructureData=buffers_[Scratch]->GetGPUVirtualAddress();
        build.Inputs=inputs(false);build.Inputs.pGeometryDescs=&geometry;
        build.DestAccelerationStructureData=buffers_[Bottom]->GetGPUVirtualAddress();
        cmd->BuildRaytracingAccelerationStructure(&build,0,nullptr);
        D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        cmd->ResourceBarrier(1,&barrier); // BLAS visible and shared scratch available
        build.Inputs=inputs(true);build.Inputs.InstanceDescs=buffers_[Instance]->GetGPUVirtualAddress();
        build.DestAccelerationStructureData=buffers_[Top]->GetGPUVirtualAddress();
        cmd->BuildRaytracingAccelerationStructure(&build,0,nullptr);
        cmd->ResourceBarrier(1,&barrier);
        return build.DestAccelerationStructureData;
    }
};
#endif
}
