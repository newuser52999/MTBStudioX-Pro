#pragma once
namespace mtb::settings {
enum class Graphics { DirectX12, Vulkan, OpenGL };
enum class Physics { MTBX1, MTBX2, MTBX3, PhysX };
enum class Compute { Automatic, CPU, GPU, NPU };
struct Preferences { Graphics graphics=Graphics::DirectX12; Physics physics=Physics::MTBX1; Compute compute=Compute::Automatic; bool online=false; bool monitoring=true; unsigned interval=1; };
inline bool valid(const Preferences& p) {
 return static_cast<unsigned>(p.graphics)<3 && static_cast<unsigned>(p.physics)<4 && static_cast<unsigned>(p.compute)<4 && p.interval<4;
}
}
