#include "../Source/Core/lsr_graphics_diagnostics.hpp"
int main(){
 using namespace mtb::lsr;
 GraphicsDiagnostics d;
 if(can_offer_rra(d)||can_capture_bvh(d)||can_capture_ray_history(d))return 1;
 d.api=GraphicsApi::DirectX12;d.ray_tracing=RayTraceSupport::Supported;d.rra_installed=true;
 if(can_offer_rra(d))return 2;
 d.user_opt_in=true;
 if(!can_offer_rra(d)||can_capture_bvh(d))return 3;
 d.capture_enabled=true;d.rebuild_acceleration_each_frame=true;
 if(!can_capture_bvh(d)||can_capture_ray_history(d))return 4;
 d.rebuild_commands_each_frame=true;
 if(!can_capture_ray_history(d))return 5;
 d.api=GraphicsApi::Vulkan;
 if(!can_capture_ray_history(d))return 6;
 d.api=GraphicsApi::OpenGL;
 if(can_offer_rra(d)||can_capture_bvh(d))return 7;
 d.api=GraphicsApi::Vulkan;d.ray_tracing=RayTraceSupport::Unknown;
 if(can_offer_rra(d))return 8;
 using R=DiagnosticReadiness;
 for(unsigned api=0;api<5;++api)
 for(unsigned rt=0;rt<3;++rt)
 for(unsigned flags=0;flags<32;++flags){
  GraphicsDiagnostics x;
  x.api=static_cast<GraphicsApi>(api);
  x.ray_tracing=static_cast<RayTraceSupport>(rt);
  x.user_opt_in=(flags&1)!=0;
  x.rra_installed=(flags&2)!=0;
  x.capture_enabled=(flags&4)!=0;
  x.rebuild_acceleration_each_frame=(flags&8)!=0;
  x.rebuild_commands_each_frame=(flags&16)!=0;
  const R expected=!x.user_opt_in?R::OptInRequired:
   !x.rra_installed?R::ToolUnavailable:
   (api>1)?R::ApiUnsupported:
   (rt!=2)?R::RayTracingUnavailable:
   !x.capture_enabled?R::CaptureDisabled:
   !x.rebuild_acceleration_each_frame?R::AccelerationRebuildRequired:
   !x.rebuild_commands_each_frame?R::CommandRebuildRequired:R::Ready;
  if(ray_history_readiness(x)!=expected)return 9;
  if((expected==R::Ready)!=can_capture_ray_history(x))return 10;
 }
 return 0;
}
