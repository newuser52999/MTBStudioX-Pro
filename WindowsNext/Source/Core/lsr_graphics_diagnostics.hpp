#pragma once
// MTB LSR renderer diagnostics policy. No external runtime dependencies.
#include <cstdint>
namespace mtb::lsr {
enum class GraphicsApi : std::uint8_t {DirectX12, Vulkan, OpenGL, Metal, Unknown};
enum class RayTraceSupport : std::uint8_t {Unknown, Unsupported, Supported};
enum class DiagnosticTool : std::uint8_t {None, RadeonRaytracingAnalyzer};
struct GraphicsDiagnostics {
 GraphicsApi api=GraphicsApi::Unknown;
 RayTraceSupport ray_tracing=RayTraceSupport::Unknown;
 bool user_opt_in=false;
 bool rra_installed=false;
 bool capture_enabled=false;
 bool rebuild_acceleration_each_frame=false;
 bool rebuild_commands_each_frame=false;
};
inline constexpr bool rra_api_supported(GraphicsApi api){
 return api==GraphicsApi::DirectX12||api==GraphicsApi::Vulkan;
}
inline constexpr bool can_offer_rra(const GraphicsDiagnostics& d){
 return d.user_opt_in&&d.rra_installed&&rra_api_supported(d.api)&&
  d.ray_tracing==RayTraceSupport::Supported;
}
inline constexpr bool can_capture_bvh(const GraphicsDiagnostics& d){
 return can_offer_rra(d)&&d.capture_enabled&&d.rebuild_acceleration_each_frame;
}
inline constexpr bool can_capture_ray_history(const GraphicsDiagnostics& d){
 return can_capture_bvh(d)&&d.rebuild_commands_each_frame;
}
// Explain the first unmet prerequisite without launching external tools.
enum class DiagnosticReadiness : std::uint8_t {
 OptInRequired, ToolUnavailable, ApiUnsupported, RayTracingUnavailable,
 CaptureDisabled, AccelerationRebuildRequired, CommandRebuildRequired, Ready
};
inline constexpr DiagnosticReadiness ray_history_readiness(const GraphicsDiagnostics& d){
 if(!d.user_opt_in)return DiagnosticReadiness::OptInRequired;
 if(!d.rra_installed)return DiagnosticReadiness::ToolUnavailable;
 if(!rra_api_supported(d.api))return DiagnosticReadiness::ApiUnsupported;
 if(d.ray_tracing!=RayTraceSupport::Supported)return DiagnosticReadiness::RayTracingUnavailable;
 if(!d.capture_enabled)return DiagnosticReadiness::CaptureDisabled;
 if(!d.rebuild_acceleration_each_frame)return DiagnosticReadiness::AccelerationRebuildRequired;
 if(!d.rebuild_commands_each_frame)return DiagnosticReadiness::CommandRebuildRequired;
 return DiagnosticReadiness::Ready;
}
inline constexpr const char* diagnostic_readiness_message(DiagnosticReadiness status){
 switch(status){
 case DiagnosticReadiness::OptInRequired:return "Enable optional GPU diagnostics.";
 case DiagnosticReadiness::ToolUnavailable:return "Radeon Raytracing Analyzer not detected.";
 case DiagnosticReadiness::ApiUnsupported:return "Select a supported DirectX 12 or Vulkan renderer.";
 case DiagnosticReadiness::RayTracingUnavailable:return "Ray tracing support not confirmed.";
 case DiagnosticReadiness::CaptureDisabled:return "Capture is disabled.";
 case DiagnosticReadiness::AccelerationRebuildRequired:return "Acceleration structure rebuild required.";
 case DiagnosticReadiness::CommandRebuildRequired:return "Command rebuild required.";
 case DiagnosticReadiness::Ready:return "Ray history capture prerequisites satisfied.";
 }
 return "Unknown diagnostic status.";
}
inline constexpr const char* ray_history_status_text(const GraphicsDiagnostics& d){
 return diagnostic_readiness_message(ray_history_readiness(d));
}
}
