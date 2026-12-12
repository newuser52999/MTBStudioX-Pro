#pragma once
// Original MTB LSR capability contract; no vendor-specific dependencies.
#include <cstdint>
namespace mtb::lsr {
enum class Provider : std::uint8_t {CpuReference, DirectX12, Vulkan, OptixOptional};
enum class Integrator : std::uint8_t {DirectLighting, PathTracing};
enum class Sampling : std::uint8_t {Independent, Stratified, CorrelatedMultiJittered};
struct RenderFeatures {
 Provider provider=Provider::CpuReference;
 bool available=false;
 bool ray_acceleration=false;
 bool multiple_importance_sampling=false;
 bool pbr_materials=false;
 bool hdr_denoise=false;
 bool environment_lighting=false;
 bool progressive_accumulation=false;
 bool vendor_specific=false;
};
inline constexpr RenderFeatures cpu_reference_features() {
 // CPU path reference has no accelerated ray hierarchy and is not a complete renderer.
 return {Provider::CpuReference,true,false,false,false,false,false,false,false};
}
inline constexpr RenderFeatures unavailable_provider(Provider p){
 return {p,false,false,false,false,false,false,false,p==Provider::OptixOptional};
}
inline bool can_render(const RenderFeatures& features,Integrator mode){
 return features.available&&(mode==Integrator::DirectLighting||
  (mode==Integrator::PathTracing&&
   (features.provider==Provider::CpuReference||features.ray_acceleration)));
}
struct RenderSettings {
 Integrator integrator=Integrator::PathTracing;
 Sampling sampling=Sampling::Independent;
 std::uint32_t samples_per_pixel=16;
 std::uint32_t max_bounces=8;
 bool denoise=false;
 bool valid(const RenderFeatures& f)const{
  if(!can_render(f,integrator)||samples_per_pixel==0||samples_per_pixel>65536||
     max_bounces==0||max_bounces>64)return false;
  if(denoise&&!f.hdr_denoise)return false;
  if(sampling==Sampling::CorrelatedMultiJittered&&!f.multiple_importance_sampling)return false;
  return true;
 }
};
}
