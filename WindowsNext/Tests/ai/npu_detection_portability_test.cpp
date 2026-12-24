#include "../../Source/Core/npu_detection.hpp"

#include <cstdint>
#include <iostream>

int main() {
  const auto status = mtb::detect_npu();
#if defined(_WIN32) && defined(MTB_ENABLE_DXCORE_NPU)
  if (status != mtb::NpuStatus::Unknown &&
      status != mtb::NpuStatus::NotDetected &&
      status != mtb::NpuStatus::Detected) {
    std::cerr << "invalid NPU status enum value\n";
    return 1;
  }
#else
  if (status != mtb::NpuStatus::Unknown) {
    std::cerr << "platform without DXCore must report Unknown\n";
    return 1;
  }
#endif
  static_assert(static_cast<std::uint8_t>(mtb::NpuStatus::Unknown) == 0);
  static_assert(static_cast<std::uint8_t>(mtb::NpuStatus::NotDetected) == 1);
  static_assert(static_cast<std::uint8_t>(mtb::NpuStatus::Detected) == 2);
  std::cout << "NPU portability test passed\n";
  return 0;
}
