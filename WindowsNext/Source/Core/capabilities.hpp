#pragma once
#include "settings.hpp"
namespace mtb::settings {
struct Capabilities { bool cpu=true,gpu=false,npu=false,dx12=false,vulkan=false,opengl=false; };
inline bool available(Graphics g,const Capabilities& c){
 switch(g){case Graphics::DirectX12:return c.dx12;case Graphics::Vulkan:return c.vulkan;case Graphics::OpenGL:return c.opengl;}return false;
}
inline Compute resolve(Compute requested,const Capabilities& c){
 if(requested==Compute::Automatic){if(c.gpu)return Compute::GPU;if(c.cpu)return Compute::CPU;return Compute::Automatic;}
 if((requested==Compute::CPU&&c.cpu)||(requested==Compute::GPU&&c.gpu)||(requested==Compute::NPU&&c.npu))return requested;
 return Compute::Automatic;
}
}
