#include "mtbx/procgen/generation.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace mtbx::procgen {
MeshResult build_terrain_mesh(const Terrain& t) {
 MeshResult out{};
 if(t.samples_x<2U||t.samples_z<2U) {
  out.status={Error::InvalidDimensions,"terrain mesh needs at least 2 samples per axis"}; return out;
 }
 const std::uint64_t count=static_cast<std::uint64_t>(t.samples_x)*t.samples_z;
 if(count>1'048'576ULL||count>static_cast<std::uint64_t>(UINT32_MAX)) {
  out.status={Error::ResourceLimit,"terrain mesh vertex cap exceeded"}; return out;
 }
 if(!std::isfinite(t.size_x)||!std::isfinite(t.size_z)||t.size_x<=0.0||t.size_z<=0.0) {
  out.status={Error::InvalidNumber,"terrain mesh dimensions must be finite and positive"}; return out;
 }
 const auto n=static_cast<std::size_t>(count);
 if(t.heights.size()!=n||t.normals.size()!=n) {
  out.status={Error::InvalidDimensions,"height and normal arrays must match terrain dimensions"}; return out;
 }
 for(std::size_t i=0;i<n;++i) {
  const auto& p=t.normals[i];
  if(!std::isfinite(t.heights[i])||!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) {
   out.status={Error::InvalidNumber,"terrain contains non-finite height or normal"}; return out;
  }
 }
 const auto vertex_count=static_cast<std::uint32_t>(count);
 const std::uint64_t quad_count=static_cast<std::uint64_t>(t.samples_x-1U)*(t.samples_z-1U);
 if(quad_count>static_cast<std::uint64_t>(UINT32_MAX)/6ULL) {
  out.status={Error::ResourceLimit,"terrain mesh index cap exceeded"}; return out;
 }
 out.mesh.vertices.reserve(n);
 out.mesh.indices.reserve(static_cast<std::size_t>(quad_count*6ULL));
 out.mesh.bounds.minimum={0.0,t.heights[0],0.0};
 out.mesh.bounds.maximum={t.size_x,t.heights[0],t.size_z};
 for(std::uint32_t z=0;z<t.samples_z;++z) {
  for(std::uint32_t x=0;x<t.samples_x;++x) {
   const auto i=static_cast<std::size_t>(z)*t.samples_x+x;
   const double px=t.size_x*static_cast<double>(x)/static_cast<double>(t.samples_x-1U);
   const double pz=t.size_z*static_cast<double>(z)/static_cast<double>(t.samples_z-1U);
   out.mesh.vertices.push_back({{px,t.heights[i],pz},t.normals[i],
    static_cast<double>(x)/static_cast<double>(t.samples_x-1U),
    static_cast<double>(z)/static_cast<double>(t.samples_z-1U)});
   if(t.heights[i]<out.mesh.bounds.minimum.y) out.mesh.bounds.minimum.y=t.heights[i];
   if(t.heights[i]>out.mesh.bounds.maximum.y) out.mesh.bounds.maximum.y=t.heights[i];
  }
 }
 for(std::uint32_t z=0;z+1U<t.samples_z;++z) {
  for(std::uint32_t x=0;x+1U<t.samples_x;++x) {
   const std::uint32_t a=z*t.samples_x+x, b=(z+1U)*t.samples_x+x;
   const std::uint32_t c=a+1U, d=b+1U;
   out.mesh.indices.insert(out.mesh.indices.end(),{a,b,c,c,b,d});
  }
 }
 if(out.mesh.vertices.size()!=static_cast<std::size_t>(vertex_count)) {
  out.status={Error::ResourceLimit,"terrain mesh vertex count mismatch"}; return out;
 }
 return out;
}
} // namespace mtbx::procgen
