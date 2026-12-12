#include "../Source/Core/dx12_sprite_cache.hpp"
#include "../Source/Core/dx12_fence.hpp"
int main(){
 mtb::sprites::Dx12SpriteCache cache;mtb::RgbaImage image;
 if(cache.start(nullptr,4)||cache.add(nullptr,nullptr,1,image)||cache.contains(1)||!cache.slots().empty())return 1;
 if(cache.allocated_texture_bytes()!=0||cache.budget_bytes()!=256ull*1024*1024)return 2;
 cache.release_staging_after_fence();cache.reset_after_fence();if(cache.allocated_texture_bytes()!=0||!cache.slots().empty())return 3;
 mtb::Dx12Device d;if(!d.start_warp())return 77;
 if(!cache.start(d.device(),2))return 4;
 Microsoft::WRL::ComPtr<ID3D12CommandAllocator> a;Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> l;
 if(FAILED(d.device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(a.GetAddressOf())))||FAILED(d.device()->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,a.Get(),nullptr,IID_PPV_ARGS(l.GetAddressOf()))))return 5;
 image.width=2;image.height=2;image.pixels.resize(16);
 if(!cache.add(d.device(),l.Get(),1,image)||!cache.add(d.device(),l.Get(),2,image))return 6;
 mtb::Dx12Fence fence;if(!fence.start(d)||FAILED(l->Close()))return 7;
 ID3D12CommandList* lists[]={l.Get()};d.queue()->ExecuteCommandLists(1,lists);if(!fence.wait_idle(d))return 8;
 auto bytes=cache.allocated_texture_bytes();auto slot=cache.slots()[0].slot;
 if(!cache.remove_after_fence(1)||cache.remove_after_fence(1)||cache.contains(1)||!cache.contains(2)||cache.allocated_texture_bytes()>=bytes)return 9;
 if(FAILED(a->Reset())||FAILED(l->Reset(a.Get(),nullptr))||!cache.add(d.device(),l.Get(),3,image))return 10;
 if(FAILED(l->Close()))return 11;d.queue()->ExecuteCommandLists(1,lists);if(!fence.wait_idle(d))return 12;
 if(cache.slots().back().slot!=slot||cache.allocated_texture_bytes()!=bytes||!cache.contains(2)||!cache.contains(3))return 13;
 cache.reset_after_fence();return 0;
}
