#pragma once
#include "dx12_viewport.hpp"
#include "dx12_sprite_draw.hpp"
namespace mtb::sprites {
// Resources must remain alive until GPU completion, including on timeout.
inline bool present_sprites(Dx12Viewport& viewport,Dx12Device& device,const Dx12SpritePipeline& pipeline,const Dx12SpriteBuffer& buffer,const VertexBatch& batch,const Dx12SpriteTextures& textures,const std::vector<TextureSlot>& slots,bool monitor=true){
 return viewport.clear_frame(device,monitor,[&](ID3D12GraphicsCommandList* list){return record_sprites(list,pipeline,buffer,batch,textures,slots);});
}
}
