#include "../Source/Core/dx12_sprite_upload.hpp"
#include "../Source/Core/dx12_fence.hpp"
int main(){
 mtb::Dx12Device d;if(!d.start_warp())return 77;
 Microsoft::WRL::ComPtr<ID3D12CommandAllocator> a;Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> l;
 if(FAILED(d.device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(a.GetAddressOf())))||FAILED(d.device()->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,a.Get(),nullptr,IID_PPV_ARGS(l.GetAddressOf()))))return 1;
 mtb::sprites::TextureUpload upload;std::uint8_t pixels[24]={};
 if(!mtb::sprites::record_texture_upload(d.device(),l.Get(),3,2,pixels,sizeof(pixels),upload)||!upload.texture||!upload.staging)return 2;
 if(FAILED(l->Close()))return 3;
 mtb::Dx12Fence fence;if(!fence.start(d))return 4;
 ID3D12CommandList* lists[]={l.Get()};d.queue()->ExecuteCommandLists(1,lists);
 if(!fence.wait_idle(d))return 5;
 return 0;
}
