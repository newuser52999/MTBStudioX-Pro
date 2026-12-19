#pragma once
// Compatibility wrapper: the native shell's NPU check. Uses DXCore loaded at
// run time (system_info.hpp), so no SDK flag is needed and older Windows
// simply reports Unknown. An NPU is reported only when Windows lists one.
#include "system_info.hpp"
namespace mtb {
enum class NpuStatus { Unknown, NotDetected, Detected };
inline NpuStatus detect_npu(){
 switch(system::detect_npu()){
  case system::Detection::Detected:return NpuStatus::Detected;
  case system::Detection::NotDetected:return NpuStatus::NotDetected;
  default:return NpuStatus::Unknown;
 }
}
}
