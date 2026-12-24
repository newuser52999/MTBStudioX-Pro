// Native Windows, offscreen Direct3D 12 with Microsoft's WARP adapter.
// Run the editor's actual upload, vertex, pixel, blending and draw commands.
#include "../../Source/Core/dx12_image_preview.hpp"
#include "../../Source/Core/intelligence/render_validation.hpp"
#include <iostream>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
namespace lab=mtb::ai::v2::resize_lab;
#define REQUIRE(expr) do{if(!(expr))throw std::runtime_error(#expr);}while(false)
constexpr UINT width=20,height=16;

static lab::Bytes draw(mtb::Dx12Device& device,const mtb::RgbaImage& input,mtb::upscale::RenderPlan plan){
    auto* d=device.device();
    mtb::sprites::ImagePreview preview;
    REQUIRE(preview.prepare(device,input,width,height,plan));
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    REQUIRE(SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator))));
    REQUIRE(SUCCEEDED(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list))));
    ComPtr<ID3D12Resource> target,readback;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width=width;
    desc.Height=height;
    desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    REQUIRE(SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&target))));
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 total=0;
    d->GetCopyableFootprints(&desc,0,1,0,&footprint,nullptr,nullptr,&total);
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=total;
    desc.Height=1;
    desc.Flags=D3D12_RESOURCE_FLAG_NONE;
    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Format=DXGI_FORMAT_UNKNOWN;
    heap.Type=D3D12_HEAP_TYPE_READBACK;
    REQUIRE(SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback))));
    D3D12_DESCRIPTOR_HEAP_DESC views{};
    views.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    views.NumDescriptors=1;
    ComPtr<ID3D12DescriptorHeap> rtv;
    REQUIRE(SUCCEEDED(d->CreateDescriptorHeap(&views,IID_PPV_ARGS(&rtv))));
    auto handle=rtv->GetCPUDescriptorHandleForHeapStart();
    d->CreateRenderTargetView(target.Get(),nullptr,handle);
    const float clear[]={0,0,0,1};
    list->ClearRenderTargetView(handle,clear,0,nullptr);
    list->OMSetRenderTargets(1,&handle,FALSE,nullptr);
    D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
    D3D12_RECT bounds{0,0,LONG(width),LONG(height)};
    list->RSSetViewports(1,&viewport);
    list->RSSetScissorRects(1,&bounds);
    REQUIRE(preview.record(device,list.Get(),input));
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Transition={target.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                        D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE};
    list->ResourceBarrier(1,&barrier);
    D3D12_TEXTURE_COPY_LOCATION src{},dst{};
    src.pResource=target.Get();
    src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource=readback.Get();
    dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint=footprint;
    list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    REQUIRE(SUCCEEDED(list->Close()));
    mtb::Dx12Fence fence;
    REQUIRE(fence.start(device));
    ID3D12CommandList* lists[]={list.Get()};
    device.queue()->ExecuteCommandLists(1,lists);
    REQUIRE(fence.wait_idle(device));
    lab::Bytes result(width*height*4);
    void* mapped=nullptr;
    REQUIRE(SUCCEEDED(readback->Map(0,nullptr,&mapped)));
    for(UINT y=0;y<height;++y)
        std::memcpy(&result[y*width*4],static_cast<const BYTE*>(mapped)+
                    footprint.Offset+y*footprint.Footprint.RowPitch,width*4);
    D3D12_RANGE written{0,0};
    readback->Unmap(0,&written);
    return result;
}

int main(){
    try{
        mtb::Dx12Device device;
        REQUIRE(device.start_warp());
        mtb::RgbaImage input{60,48,{}};
        // Each 3x3 region contains six opaque cyan samples and hidden magenta.
        for(unsigned y=0;y<input.height;++y)for(unsigned x=0;x<input.width;++x){
            using Color=std::array<std::uint8_t,4>;
            const auto color=x%3==1 ? Color{255,0,255,0} : Color{0,255,255,255};
            input.pixels.insert(input.pixels.end(),color.begin(),color.end());
        }
        const auto checks=lab::validate_render();
        REQUIRE(checks.verified && lab::validate(lab::Filter::Coverage,lab::reduce).verified);
        const auto original=draw(device,input,{});
        const auto active=draw(device,input,{true});
        const auto reverted=draw(device,input,{});
        REQUIRE(original==reverted && active!=original);
        for(std::size_t i=0;i<active.size();i+=4){
            REQUIRE(original[i]==0 && original[i+1]==0 && original[i+2]==0 && original[i+3]==255);
            REQUIRE(active[i]==0 && active[i+1]==170 && active[i+2]==170 && active[i+3]==255);
        }
        std::cout<<"PASS Direct3D 12 WARP preview: 320 pixels per draw, baseline black, "
                    "verified RGBA (0,170,170,255), byte-exact rollback\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"DX12 render check failed: "<<e.what()<<'\n';return 1;}
}
