#pragma once
#include "mtbx/procgen/generation.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mtbx::production::detail {
// Locate the actual generated mesh cell, not an idealized grid coordinate.
template<class Coordinate>
std::uint32_t cell_index(std::uint32_t count,double p,Coordinate coordinate) noexcept {
 std::uint32_t lo=0U, hi=count-1U;
 while(hi-lo>1U) {
  const auto mid=lo+(hi-lo)/2U;
  if(coordinate(mid)<=p) lo=mid; else hi=mid;
 }
 return lo;
}
template<class Position>
double grid_height(std::uint32_t width,std::uint32_t depth,double x,double z,Position at) noexcept {
 const auto ix=cell_index(width,x,[&](std::uint32_t i){return at(i,0U).x;});
 const auto iz=cell_index(depth,z,[&](std::uint32_t i){return at(0U,i).z;});
 const auto& a=at(ix,iz); const auto& b=at(ix,iz+1U);
 const auto& c=at(ix+1U,iz); const auto& d=at(ix+1U,iz+1U);
 const double u=std::clamp((x-a.x)/(c.x-a.x),0.0,1.0);
 const double v=std::clamp((z-a.z)/(b.z-a.z),0.0,1.0);
 // Mesh indices are a,b,c and c,b,d. Interpolate the shared diagonal
 // and then toward the opposite vertex; bounded lerps avoid height overflow.
 const double sum=u+v;
 if(sum<=1.0) {
  if(sum==0.0) return a.y;
  return std::lerp(a.y,std::lerp(c.y,b.y,v/sum),sum);
 }
 const double s=(1.0-u)+(1.0-v);
 if(s==0.0) return d.y;
 return std::lerp(d.y,std::lerp(b.y,c.y,(1.0-v)/s),s);
}
// Round endpoints to the destination representation before choosing the
// triangle. The interpolation itself stays in double for both consumers.
template<class Scalar=double>
double sample_height(const procgen::Terrain& terrain,const procgen::TerrainMesh& mesh,
 double x,double z) noexcept {
 const auto at=[&](std::uint32_t ix,std::uint32_t iz)->procgen::Vec3 {
  const auto& v=mesh.vertices[static_cast<std::size_t>(iz)*terrain.samples_x+ix].position;
  return {static_cast<Scalar>(v.x),static_cast<Scalar>(v.y),static_cast<Scalar>(v.z)};
 };
 return grid_height(terrain.samples_x,terrain.samples_z,x,z,at);
}
} // namespace mtbx::production::detail
