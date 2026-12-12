#include "../Source/Core/dx12_sprite_textures.hpp"
#include "../Source/Core/dx12_device.hpp"
int main(){
 mtb::Dx12Device d;if(!d.start_warp())return 77;
 mtb::sprites::Dx12SpriteTextures textures;
 if(!textures.start(d.device(),4)||!textures.heap())return 1;
 D3D12_GPU_DESCRIPTOR_HANDLE h{};
 if(textures.handle(0,h)||textures.bind(d.device(),0,nullptr)||textures.start(d.device(),4))return 2;
 D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=1;heap.VisibleNodeMask=1;
 D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=4;desc.Height=4;desc.DepthOrArraySize=1;desc.MipLevels=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
 Microsoft::WRL::ComPtr<ID3D12Resource> resource;
 if(FAILED(d.device()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(resource.GetAddressOf()))))return 3;
 if(!textures.bind(d.device(),1,resource.Get())||!textures.handle(1,h)||!h.ptr||textures.bind(d.device(),1,resource.Get())||textures.handle(4,h))return 4;
 return 0;
}
