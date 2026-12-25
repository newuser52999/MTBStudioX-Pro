#pragma once
#include "dx12_viewport.hpp"
#include "dx12_sprite_draw.hpp"
#include "sprite_character_set.hpp"
namespace mtb::sprites {
// Resources must remain alive until GPU completion, including on timeout.
// A pipeline built for another back-buffer format is refused before any
// command is recorded (the debug layer would report the mismatch on draw).
inline bool present_sprites(Dx12Viewport& viewport,Dx12Device& device,const Dx12SpritePipeline& pipeline,const Dx12SpriteBuffer& buffer,const VertexBatch& batch,const Dx12SpriteTextures& textures,const std::vector<TextureSlot>& slots,bool monitor=true){
 if(!pipeline.state||pipeline.format!=viewport.format())return false;
 return viewport.clear_frame(device,monitor,[&](ID3D12GraphicsCommandList* list){return record_sprites(list,pipeline,buffer,batch,textures,slots);});
}
// Caller owns buffer and must wait for prior GPU use before replacing it.
inline bool present_characters(Dx12Viewport& viewport,Dx12Device& device,const Dx12SpritePipeline& pipeline,Dx12SpriteBuffer& buffer,const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& bindings,const Dx12SpriteTextures& textures,const std::vector<TextureSlot>& slots,double width,double height,bool monitor=true){
 if(!device.active()||!viewport.frame_ready())return false;
 VertexBatch batch;
 if(!prepare_character_batch(scene,characters,bindings,width,height,batch))return false;
 if(batch.vertices.empty())return viewport.clear_frame(device,monitor);
 if(!upload_vertices(device.device(),batch,buffer))return false;
 return present_sprites(viewport,device,pipeline,buffer,batch,textures,slots,monitor);
}
}
