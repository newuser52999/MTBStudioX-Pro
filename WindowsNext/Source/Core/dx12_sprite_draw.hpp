#pragma once
#include "dx12_sprite_pipeline.hpp"
#include "dx12_sprite_buffer.hpp"
#include "dx12_sprite_textures.hpp"
namespace mtb::sprites {
struct TextureSlot {std::uint64_t id; UINT slot;};
// Caller sets render target, viewport, scissor and resource states, and retains resources through fence completion.
inline bool record_sprites(ID3D12GraphicsCommandList* list,const Dx12SpritePipeline& pipeline,const Dx12SpriteBuffer& buffer,const VertexBatch& batch,const Dx12SpriteTextures& textures,const std::vector<TextureSlot>& slots){
 if(!list||!pipeline.root||!pipeline.state||!buffer.resource||!textures.heap()||buffer.view.StrideInBytes!=sizeof(Vertex)||batch.vertices.size()!=buffer.view.SizeInBytes/sizeof(Vertex))return false;
 std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> handles;
 for(const auto& range:batch.ranges){
  if(!range.count||range.count%3||range.first>batch.vertices.size()||range.count>batch.vertices.size()-range.first)return false;
  auto it=std::find_if(slots.begin(),slots.end(),[&](const TextureSlot& s){return s.id==range.texture_id;});
  D3D12_GPU_DESCRIPTOR_HANDLE h{};
  if(it==slots.end()||!textures.handle(it->slot,h))return false;
  handles.push_back(h);
 }
 list->SetGraphicsRootSignature(pipeline.root.Get());list->SetPipelineState(pipeline.state.Get());
 ID3D12DescriptorHeap* heaps[]={textures.heap()};list->SetDescriptorHeaps(1,heaps);
 list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);list->IASetVertexBuffers(0,1,&buffer.view);
 for(std::size_t i=0;i<batch.ranges.size();++i){
  list->SetGraphicsRootDescriptorTable(0,handles[i]);
  list->DrawInstanced(batch.ranges[i].count,1,batch.ranges[i].first,0);
 }
 return true;
}
}
