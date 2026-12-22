// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include "morph.hpp"
#include <span>
namespace mtb::character::geometry {
struct WeightedTarget { std::span<const Delta> deltas; double weight; };
inline bool blend_targets(std::span<const Vec3> base,std::span<const WeightedTarget> targets,std::vector<Vec3>& out) {
 if(base.empty()||base.size()>1000000||targets.size()>512) return false;
 std::size_t total=0;
 for(auto t:targets) {
  if(t.deltas.size()>8000000-total||!std::isfinite(t.weight)||t.weight<0||t.weight>1) return false;
  total+=t.deltas.size();
 }
 std::vector<Vec3> next(base.begin(),base.end());
 for(auto v:next) if(!finite(v)) return false;
 std::vector<unsigned> seen(base.size()); unsigned epoch=0;
 for(auto t:targets) {
  ++epoch;
  for(auto d:t.deltas) {
   if(d.index>=next.size()||seen[d.index]==epoch||!finite(d.offset)) return false;
   seen[d.index]=epoch;
   auto& v=next[d.index];
   v.x+=t.weight*d.offset.x; v.y+=t.weight*d.offset.y; v.z+=t.weight*d.offset.z;
   if(!finite(v)) return false;
  }
 }
 out=std::move(next); return true;
}
}
