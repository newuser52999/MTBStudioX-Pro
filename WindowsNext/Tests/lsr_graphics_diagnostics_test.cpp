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
 return 0;
}
