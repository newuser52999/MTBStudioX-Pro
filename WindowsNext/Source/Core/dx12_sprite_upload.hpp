#pragma once
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
#include <cstddef>
namespace mtb::sprites {
struct TextureUpload {
 Microsoft::WRL::ComPtr<ID3D12Resource> texture,staging;
};
// Retain both resources until the command queue fence completes.
inline bool record_texture_upload(ID3D12Device* device,ID3D12GraphicsCommandList* list,UINT width,UINT height,const std::uint8_t* pixels,std::size_t bytes,TextureUpload& output,ai::v2::gpu::Fault* fault=nullptr){
 if(!device||!list||!pixels||!width||!height||width>16384||height>16384||bytes!=std::size_t(width)*height*4||output.texture||output.staging)return false;
#ifdef MTB_DX12_TEST_STATUS
 if(dx12_failed(MTB_DX12_TEST_STATUS(SpriteUpload),fault))return false;
#endif
 TextureUpload next;
 D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
 D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=width;desc.Height=height;desc.DepthOrArraySize=1;desc.MipLevels=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
 if(dx12_failed(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(next.texture.GetAddressOf())),fault))return false;
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};UINT rows=0;UINT64 rowBytes=0,total=0;
 device->GetCopyableFootprints(&desc,0,1,0,&footprint,&rows,&rowBytes,&total);
 if(rows!=height||rowBytes!=UINT64(width)*4||!total)return false;
 heap.Type=D3D12_HEAP_TYPE_UPLOAD;
 D3D12_RESOURCE_DESC buffer{};buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buffer.Width=total;buffer.Height=1;buffer.DepthOrArraySize=1;buffer.MipLevels=1;buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 if(dx12_failed(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(next.staging.GetAddressOf())),fault))return false;
 void* raw=nullptr;D3D12_RANGE read{0,0};
 if(dx12_failed(next.staging->Map(0,&read,&raw),fault))return false;
 for(UINT y=0;y<height;++y)std::memcpy(static_cast<std::uint8_t*>(raw)+footprint.Offset+std::size_t(y)*footprint.Footprint.RowPitch,pixels+std::size_t(y)*width*4,std::size_t(width)*4);
 D3D12_RANGE written{0,static_cast<SIZE_T>(total)};next.staging->Unmap(0,&written);
 D3D12_TEXTURE_COPY_LOCATION dst{},src{};dst.pResource=next.texture.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;src.pResource=next.staging.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;src.PlacedFootprint=footprint;
 list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
 D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;barrier.Transition={next.texture.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};list->ResourceBarrier(1,&barrier);
 output=next;return true;
}
}
