#pragma once
#include "mtbx/procgen/generation.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace mtbx::character {
struct TerrainSurfaceSample {
 procgen::Vec3 position{};
 procgen::Vec3 normal{0.0,1.0,0.0};
 double slope_degrees{0.0};
};
struct FootContactSettings {
 double sole_clearance{0.02};
 double maximum_slope_degrees{55.0};
};
inline bool sample_terrain_surface(const procgen::Terrain& terrain,double x,double z,
                                   TerrainSurfaceSample& output) noexcept {
 if(terrain.samples_x<2U||terrain.samples_z<2U||
    !std::isfinite(terrain.size_x)||!std::isfinite(terrain.size_z)||
    terrain.size_x<=0.0||terrain.size_z<=0.0||
    !std::isfinite(x)||!std::isfinite(z)) return false;
 const std::uint64_t count=static_cast<std::uint64_t>(terrain.samples_x)*terrain.samples_z;
 if(count>1'048'576ULL||terrain.heights.size()!=static_cast<std::size_t>(count)) return false;
 constexpr double epsilon=1.0e-9;
 if(x< -epsilon||z< -epsilon||x>terrain.size_x+epsilon||z>terrain.size_z+epsilon) return false;
 const double gx=std::clamp(x,0.0,terrain.size_x)*
  static_cast<double>(terrain.samples_x-1U)/terrain.size_x;
 const double gz=std::clamp(z,0.0,terrain.size_z)*
  static_cast<double>(terrain.samples_z-1U)/terrain.size_z;
 const auto ix=static_cast<std::uint32_t>(std::min(std::floor(gx),
  static_cast<double>(terrain.samples_x-2U)));
 const auto iz=static_cast<std::uint32_t>(std::min(std::floor(gz),
  static_cast<double>(terrain.samples_z-2U)));
 const double tx=gx-static_cast<double>(ix),tz=gz-static_cast<double>(iz);
 const auto at=[&](std::uint32_t xx,std::uint32_t zz) {
  return terrain.heights[static_cast<std::size_t>(zz)*terrain.samples_x+xx];
 };
 const double h00=at(ix,iz),h10=at(ix+1U,iz);
 const double h01=at(ix,iz+1U),h11=at(ix+1U,iz+1U);
 if(!std::isfinite(h00)||!std::isfinite(h10)||!std::isfinite(h01)||!std::isfinite(h11)) return false;
 const double top=h00+(h10-h00)*tx;
 const double bottom=h01+(h11-h01)*tx;
 const double height=top+(bottom-top)*tz;
 const double dx=terrain.size_x/static_cast<double>(terrain.samples_x-1U);
 const double dz=terrain.size_z/static_cast<double>(terrain.samples_z-1U);
 const double dhdx=((h10-h00)*(1.0-tz)+(h11-h01)*tz)/dx;
 const double dhdz=((h01-h00)*(1.0-tx)+(h11-h10)*tx)/dz;
 const double normal_length=std::sqrt(dhdx*dhdx+1.0+dhdz*dhdz);
 if(!std::isfinite(height)||!std::isfinite(normal_length)||normal_length<=1.0e-12) return false;
 TerrainSurfaceSample candidate{};
 candidate.position={x,height,z};
 candidate.normal={-dhdx/normal_length,1.0/normal_length,-dhdz/normal_length};
 candidate.slope_degrees=std::atan(std::sqrt(dhdx*dhdx+dhdz*dhdz))*57.2957795130823208768;
 if(!std::isfinite(candidate.slope_degrees)) return false;
 output=candidate;
 return true;
}
inline bool place_foot_on_terrain(const procgen::Terrain& terrain,double desired_x,double desired_z,
                                  const FootContactSettings& settings,
                                  TerrainSurfaceSample& output) noexcept {
 if(!std::isfinite(settings.sole_clearance)||settings.sole_clearance<0.0||
    settings.sole_clearance>1000.0||
    !std::isfinite(settings.maximum_slope_degrees)||
    settings.maximum_slope_degrees<0.0||settings.maximum_slope_degrees>89.0) return false;
 TerrainSurfaceSample candidate{};
 if(!sample_terrain_surface(terrain,desired_x,desired_z,candidate)||
    candidate.slope_degrees>settings.maximum_slope_degrees) return false;
 candidate.position.y+=settings.sole_clearance;
 output=candidate;
 return true;
}
} // namespace mtbx::character
