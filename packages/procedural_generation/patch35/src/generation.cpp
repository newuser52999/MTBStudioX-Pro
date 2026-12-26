#include "mtbx/procgen/generation.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
namespace mtbx::procgen {
namespace {
constexpr std::uint64_t kMaxSamples=1'048'576ULL;
std::uint64_t mix64(std::uint64_t x) noexcept {
 x+=0x9e3779b97f4a7c15ULL;
 x=(x^(x>>30U))*0xbf58476d1ce4e5b9ULL;
 x=(x^(x>>27U))*0x94d049bb133111ebULL;
 return x^(x>>31U);
}
double unit_noise(std::int64_t x,std::int64_t z,std::uint64_t seed) noexcept {
 const auto ux=static_cast<std::uint64_t>(x);
 const auto uz=static_cast<std::uint64_t>(z);
 const std::uint64_t h=mix64(seed^(ux*0x9e3779b185ebca87ULL)^(uz*0xc2b2ae3d27d4eb4fULL));
 return static_cast<double>(h>>11U)*(1.0/9007199254740992.0)*2.0-1.0;
}
double smooth(double t) noexcept { return t*t*(3.0-2.0*t); }
double value_noise(double x,double z,std::uint64_t seed) noexcept {
 const auto ix=static_cast<std::int64_t>(std::floor(x));
 const auto iz=static_cast<std::int64_t>(std::floor(z));
 const double fx=smooth(x-static_cast<double>(ix));
 const double fz=smooth(z-static_cast<double>(iz));
 const double a=unit_noise(ix,iz,seed), b=unit_noise(ix+1,iz,seed);
 const double c=unit_noise(ix,iz+1,seed), d=unit_noise(ix+1,iz+1,seed);
 const double top=a+(b-a)*fx, bottom=c+(d-c)*fx;
 return top+(bottom-top)*fz;
}
bool finite(double x) noexcept { return std::isfinite(x); }
}
TerrainResult generate_terrain(const TerrainSettings& s) {
 TerrainResult out{};
 if(s.samples_x<2U||s.samples_z<2U) {
  out.status={Error::InvalidDimensions,"terrain needs at least 2 samples on each axis"}; return out;
 }
 const std::uint64_t count=static_cast<std::uint64_t>(s.samples_x)*s.samples_z;
 if(count>kMaxSamples) {
  out.status={Error::ResourceLimit,"terrain sample cap exceeded"}; return out;
 }
 if(!finite(s.size_x)||!finite(s.size_z)||!finite(s.base_height)||
    !finite(s.amplitude)||!finite(s.frequency)) {
  out.status={Error::InvalidNumber,"terrain parameters must be finite"}; return out;
 }
 if(s.size_x<=0.0||s.size_z<=0.0||s.amplitude<0.0||s.frequency<=0.0) {
  out.status={Error::InvalidNumber,"terrain sizes and frequency must be positive; amplitude cannot be negative"}; return out;
 }
 if(s.octaves==0U||s.octaves>12U) {
  out.status={Error::InvalidOctaves,"octaves must be in [1,12]"}; return out;
 }
 if(!finite(s.persistence)||s.persistence<=0.0||s.persistence>1.0) {
  out.status={Error::InvalidPersistence,"persistence must be in (0,1]"}; return out;
 }
 // Stay within an exactly representable lattice, including the +1 neighbor.
 const double last_index=static_cast<double>(std::max(s.samples_x,s.samples_z)-1U);
 const double max_frequency=std::ldexp(0x1p52/last_index,-static_cast<int>(s.octaves-1U));
 const double dx=s.size_x/static_cast<double>(s.samples_x-1U);
 const double dz=s.size_z/static_cast<double>(s.samples_z-1U);
 const auto numeric_failure=[](const char* detail) {
  return TerrainResult{{Error::InvalidNumber,detail},{}};
 };
 if(s.frequency>max_frequency||dx<=0.0||dz<=0.0)
  return numeric_failure("terrain lattice or grid spacing is outside representable range");
 out.terrain.samples_x=s.samples_x; out.terrain.samples_z=s.samples_z;
 out.terrain.size_x=s.size_x; out.terrain.size_z=s.size_z;
 const auto n=static_cast<std::size_t>(count);
 out.terrain.heights.resize(n); out.terrain.normals.resize(n);
 for(std::uint32_t z=0;z<s.samples_z;++z) {
  for(std::uint32_t x=0;x<s.samples_x;++x) {
   double amplitude=s.amplitude, frequency=s.frequency, total=0.0, norm=0.0;
   for(std::uint32_t octave=0;octave<s.octaves;++octave) {
    const auto octave_seed=mix64(s.seed+static_cast<std::uint64_t>(octave));
    total+=value_noise(static_cast<double>(x)*frequency,static_cast<double>(z)*frequency,octave_seed)*amplitude;
    norm+=amplitude; amplitude*=s.persistence; frequency*=2.0;
   }
   if(!finite(total)||!finite(norm)) return numeric_failure("terrain octave accumulation overflow");
   const double height=s.base_height+(norm>0.0?total/norm:0.0);
   if(!finite(height)) return numeric_failure("terrain height overflow");
   out.terrain.heights[static_cast<std::size_t>(z)*s.samples_x+x]=height;
  }
 }
 for(std::uint32_t z=0;z<s.samples_z;++z) {
  for(std::uint32_t x=0;x<s.samples_x;++x) {
   const auto at=[&](std::uint32_t xx,std::uint32_t zz) {
    return out.terrain.heights[static_cast<std::size_t>(zz)*s.samples_x+xx];
   };
   const auto xl=x==0U?x:x-1U, xr=std::min(x+1U,s.samples_x-1U);
   const auto zd=z==0U?z:z-1U, zu=std::min(z+1U,s.samples_z-1U);
   const double span_x=static_cast<double>(xr-xl)*dx;
   const double span_z=static_cast<double>(zu-zd)*dz;
   const double dhdx=span_x>0.0?(at(xr,z)-at(xl,z))/span_x:0.0;
   const double dhdz=span_z>0.0?(at(x,zu)-at(x,zd))/span_z:0.0;
   if(!finite(dhdx)||!finite(dhdz)) return numeric_failure("terrain slope overflow");
   const double len=std::sqrt(dhdx*dhdx+1.0+dhdz*dhdz);
   Vec3 normal{};
   if(finite(len)) {
    normal={-dhdx/len,1.0/len,-dhdz/len};
   } else {
    const double scale=std::max({1.0,std::abs(dhdx),std::abs(dhdz)});
    const double nx=-dhdx/scale, ny=1.0/scale, nz=-dhdz/scale;
    const double scaled_len=std::sqrt(nx*nx+ny*ny+nz*nz);
    normal={nx/scaled_len,ny/scaled_len,nz/scaled_len};
   }
   if(normal.y<=0.0) return numeric_failure("terrain normal underflow");
   out.terrain.normals[static_cast<std::size_t>(z)*s.samples_x+x]=normal;
  }
 }
 return out;
}
CharacterResult generate_humanoid_rig(const CharacterRecipe& r) {
 CharacterResult out{};
 if(!finite(r.height)||!finite(r.shoulder_width)||!finite(r.hip_width)||
    !finite(r.arm_length)||!finite(r.leg_length)||r.height<0.5||r.height>4.0||
    r.shoulder_width<=0.0||r.hip_width<=0.0||r.arm_length<=0.0||r.leg_length<=0.0||
    r.shoulder_width>r.height||r.hip_width>r.height||r.arm_length>r.height||
    r.leg_length>r.height) {
  out.status={Error::InvalidCharacter,"humanoid dimensions are non-finite or outside supported bounds"}; return out;
 }
 const double half_shoulder=r.shoulder_width*0.5, half_hip=r.hip_width*0.5;
 const double pelvis_y=r.leg_length;
 const double shoulder_y=std::min(r.height*0.78,pelvis_y+r.height*0.42);
 const double elbow_y=shoulder_y-r.arm_length*0.48;
 const double hand_y=shoulder_y-r.arm_length;
 const double wrist_x=half_shoulder+r.arm_length*0.82;
 const double knee_y=r.leg_length*0.52;
 const double ankle_y=r.leg_length*0.08;
 const double finger_step=r.arm_length*0.075;
 const std::array<Joint,52> joints{{
  {"root",-1,{0,0,0}}, {"pelvis",0,{0,pelvis_y,0}},
  {"spine",1,{0,pelvis_y+r.height*0.22,0}}, {"chest",2,{0,shoulder_y,0}},
  {"neck",3,{0,shoulder_y+r.height*0.06,0}}, {"head",4,{0,shoulder_y+r.height*0.18,0}},
  {"left_shoulder",3,{-half_shoulder,shoulder_y,0}},
  {"left_elbow",6,{-half_shoulder-r.arm_length*0.48,elbow_y,0}},
  {"left_wrist",7,{-wrist_x,shoulder_y-r.arm_length*0.82,0}},
  {"left_hand",8,{-half_shoulder-r.arm_length,hand_y,0}},
  {"right_shoulder",3,{half_shoulder,shoulder_y,0}},
  {"right_elbow",10,{half_shoulder+r.arm_length*0.48,elbow_y,0}},
  {"right_wrist",11,{wrist_x,shoulder_y-r.arm_length*0.82,0}},
  {"right_hand",12,{half_shoulder+r.arm_length,hand_y,0}},
  {"left_hip",1,{-half_hip,pelvis_y,0}},
  {"left_knee",14,{-half_hip,knee_y,0}},
  {"left_ankle",15,{-half_hip,ankle_y,0}},
  {"left_foot",16,{-half_hip,0,0}},
  {"right_hip",1,{half_hip,pelvis_y,0}},
  {"right_knee",18,{half_hip,knee_y,0}},
  {"right_ankle",19,{half_hip,ankle_y,0}},
  {"right_foot",20,{half_hip,0,0}},
  {"left_thumb_1",9,{-half_shoulder-r.arm_length-finger_step*0.55,hand_y,0.06}},
  {"left_thumb_2",22,{-half_shoulder-r.arm_length-finger_step*1.05,hand_y,0.12}},
  {"left_thumb_3",23,{-half_shoulder-r.arm_length-finger_step*1.45,hand_y,0.18}},
  {"left_index_1",9,{-half_shoulder-r.arm_length-finger_step,hand_y,0.045}},
  {"left_index_2",25,{-half_shoulder-r.arm_length-finger_step*2,hand_y,0.045}},
  {"left_index_3",26,{-half_shoulder-r.arm_length-finger_step*3,hand_y,0.045}},
  {"left_middle_1",9,{-half_shoulder-r.arm_length-finger_step,hand_y,0.015}},
  {"left_middle_2",28,{-half_shoulder-r.arm_length-finger_step*2,hand_y,0.015}},
  {"left_middle_3",29,{-half_shoulder-r.arm_length-finger_step*3,hand_y,0.015}},
  {"left_ring_1",9,{-half_shoulder-r.arm_length-finger_step,hand_y,-0.015}},
  {"left_ring_2",31,{-half_shoulder-r.arm_length-finger_step*2,hand_y,-0.015}},
  {"left_ring_3",32,{-half_shoulder-r.arm_length-finger_step*3,hand_y,-0.015}},
  {"left_little_1",9,{-half_shoulder-r.arm_length-finger_step,hand_y,-0.045}},
  {"left_little_2",34,{-half_shoulder-r.arm_length-finger_step*2,hand_y,-0.045}},
  {"left_little_3",35,{-half_shoulder-r.arm_length-finger_step*3,hand_y,-0.045}},
  {"right_thumb_1",13,{half_shoulder+r.arm_length+finger_step*0.55,hand_y,0.06}},
  {"right_thumb_2",37,{half_shoulder+r.arm_length+finger_step*1.05,hand_y,0.12}},
  {"right_thumb_3",38,{half_shoulder+r.arm_length+finger_step*1.45,hand_y,0.18}},
  {"right_index_1",13,{half_shoulder+r.arm_length+finger_step,hand_y,0.045}},
  {"right_index_2",40,{half_shoulder+r.arm_length+finger_step*2,hand_y,0.045}},
  {"right_index_3",41,{half_shoulder+r.arm_length+finger_step*3,hand_y,0.045}},
  {"right_middle_1",13,{half_shoulder+r.arm_length+finger_step,hand_y,0.015}},
  {"right_middle_2",43,{half_shoulder+r.arm_length+finger_step*2,hand_y,0.015}},
  {"right_middle_3",44,{half_shoulder+r.arm_length+finger_step*3,hand_y,0.015}},
  {"right_ring_1",13,{half_shoulder+r.arm_length+finger_step,hand_y,-0.015}},
  {"right_ring_2",46,{half_shoulder+r.arm_length+finger_step*2,hand_y,-0.015}},
  {"right_ring_3",47,{half_shoulder+r.arm_length+finger_step*3,hand_y,-0.015}},
  {"right_little_1",13,{half_shoulder+r.arm_length+finger_step,hand_y,-0.045}},
  {"right_little_2",49,{half_shoulder+r.arm_length+finger_step*2,hand_y,-0.045}},
  {"right_little_3",50,{half_shoulder+r.arm_length+finger_step*3,hand_y,-0.045}}
 }};
 out.rig.joints.assign(joints.begin(),joints.end());
 return out;
}
ScatterResult generate_scatter(const ScatterSettings& s) {
 ScatterResult out{};
 if(!finite(s.min_x)||!finite(s.max_x)||!finite(s.min_z)||!finite(s.max_z)||
    s.max_x<=s.min_x||s.max_z<=s.min_z) {
  out.status={Error::InvalidScatterBounds,"scatter bounds must be finite and increasing"}; return out;
 }
 if(!finite(s.min_spacing)||s.min_spacing<0.0) {
  out.status={Error::InvalidSpacing,"minimum spacing must be finite and non-negative"}; return out;
 }
 if(s.requested_count>4096U) {
  out.status={Error::ResourceLimit,"scatter request cap is 4096 placements"}; return out;
 }
 out.placements.reserve(s.requested_count);
 std::uint64_t state=s.seed;
 const auto random01=[&state]() {
  state+=0x9e3779b97f4a7c15ULL;
  const auto bits=mix64(state)>>11U;
  return static_cast<double>(bits)*(1.0/9007199254740992.0);
 };
 const auto coordinate=[](double lo,double hi,double t) {
  const double width=hi-lo;
  // Keep the established arithmetic on ordinary ranges; lerp handles wide bounds.
  return std::clamp(finite(width)?lo+width*t:std::lerp(lo,hi,t),lo,hi);
 };
 const std::uint32_t max_attempts=std::max(64U,s.requested_count*64U);
 for(std::uint32_t attempt=0;attempt<max_attempts&&out.placements.size()<s.requested_count;++attempt) {
  const double x=coordinate(s.min_x,s.max_x,random01());
  const double z=coordinate(s.min_z,s.max_z,random01());
  bool clear=true;
  for(const auto& p:out.placements) {
   const double dx=x-p.position.x, dz=z-p.position.z;
   // Axis rejection avoids hypot for clearly separated placements. Squaring
   // distances directly would overflow or underflow for valid finite inputs.
   if(std::abs(dx)<s.min_spacing&&std::abs(dz)<s.min_spacing&&
      std::hypot(dx,dz)<s.min_spacing) { clear=false; break; }
  }
  if(clear) out.placements.push_back({{x,0.0,z},mix64(s.seed^static_cast<std::uint64_t>(attempt))});
 }
 return out;
}
} // namespace mtbx::procgen
