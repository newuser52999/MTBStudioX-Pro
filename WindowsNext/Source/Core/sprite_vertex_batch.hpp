#pragma once
#include "sprite_quad.hpp"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>
namespace mtb::sprites {
struct DrawRange {std::uint64_t texture_id;std::uint32_t first,count;};
struct VertexBatch {std::vector<Vertex> vertices;std::vector<DrawRange> ranges;};
inline bool prepare_batch(const std::vector<Quad>& quads,VertexBatch& result,std::size_t max_vertices=600000){
 if(quads.size()>max_vertices/6||quads.size()>std::numeric_limits<std::uint32_t>::max()/6)return false;
 VertexBatch next;
 next.vertices.reserve(quads.size()*6);
 for(const auto& q:quads){
 if(!q.texture_id)return false;
 auto first=static_cast<std::uint32_t>(next.vertices.size());
 next.vertices.insert(next.vertices.end(),q.vertices.begin(),q.vertices.end());
 if(!next.ranges.empty()&&next.ranges.back().texture_id==q.texture_id)next.ranges.back().count+=6;
 else next.ranges.push_back({q.texture_id,first,6});
 }
 result=std::move(next);return true;
}
}
