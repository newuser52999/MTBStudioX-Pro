#pragma once
#include "sprite_render_commands.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <limits>
namespace mtb::sprites {
struct Vertex {float x,y,u,v;};
struct Quad {std::uint64_t texture_id;std::array<Vertex,6> vertices;};
inline std::vector<Quad> build_quads(const std::vector<RenderSprite>& commands,double width,double height){
 std::vector<Quad> out;
 if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return out;
 for(const auto& c:commands){
 const auto& b=c.sprite.bounds;
 if(!b.valid()||b.width<=0||b.height<=0||!c.texture_id)continue;
 double l=2*(b.x/width)-1,r=2*((b.x+b.width)/width)-1,t=1-2*(b.y/height),d=1-2*((b.y+b.height)/height);
 if(!std::isfinite(l)||!std::isfinite(r)||!std::isfinite(t)||!std::isfinite(d)||std::max({std::abs(l),std::abs(r),std::abs(t),std::abs(d)})>std::numeric_limits<float>::max())continue;
 if(!(c.u0>=0&&c.v0>=0&&c.u1<=1&&c.v1<=1&&c.u0<c.u1&&c.v0<c.v1))continue;
 Vertex a{float(l),float(t),float(c.u0),float(c.v0)},e{float(r),float(t),float(c.u1),float(c.v0)},f{float(r),float(d),float(c.u1),float(c.v1)},g{float(l),float(d),float(c.u0),float(c.v1)};
 out.push_back({c.texture_id,{a,e,f,a,f,g}});
 }
 return out;
}
}
