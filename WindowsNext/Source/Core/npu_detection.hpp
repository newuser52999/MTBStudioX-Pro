#pragma once

#include <cstdint>

#if defined(_WIN32)
  #include <windows.h>
  #if defined(MTB_ENABLE_DXCORE_NPU) && __has_include(<dxcore.h>) && __has_include(<wrl/client.h>)
    #include <dxcore.h>
    #include <wrl/client.h>
    #define MTB_NPU_DXCORE_AVAILABLE 1
  #endif
#endif

namespace mtb {

enum class NpuStatus : std::uint8_t {
  Unknown,
  NotDetected,
  Detected
};

// Portable by default: platforms without the optional DXCore probe report
// Unknown rather than including Windows-only headers or claiming absence.
[[nodiscard]] inline NpuStatus detect_npu() noexcept {
#if defined(MTB_NPU_DXCORE_AVAILABLE)
  Microsoft::WRL::ComPtr<IDXCoreAdapterFactory> factory;
  if (FAILED(DXCoreCreateAdapterFactory(IID_PPV_ARGS(factory.GetAddressOf())))) {
    return NpuStatus::Unknown;
  }

  const GUID attribute = DXCORE_ADAPTER_ATTRIBUTE_D3D12_GENERIC_ML;
  Microsoft::WRL::ComPtr<IDXCoreAdapterList> list;
  if (FAILED(factory->CreateAdapterList(
          1, &attribute, IID_PPV_ARGS(list.GetAddressOf())))) {
    return NpuStatus::Unknown;
  }

  const auto count = list->GetAdapterCount();
  for (std::uint32_t i = 0; i < count; ++i) {
    Microsoft::WRL::ComPtr<IDXCoreAdapter> adapter;
    if (FAILED(list->GetAdapter(i, IID_PPV_ARGS(adapter.GetAddressOf())))) {
      return NpuStatus::Unknown;
    }

    bool is_hardware = false;
    if (FAILED(adapter->GetProperty(DXCoreAdapterProperty::IsHardware,
                                    &is_hardware))) {
      return NpuStatus::Unknown;
    }

    if (is_hardware &&
        adapter->IsAttributeSupported(DXCORE_ADAPTER_ATTRIBUTE_D3D12_GENERIC_ML)) {
      return NpuStatus::Detected;
    }
  }
  return NpuStatus::NotDetected;
#else
  return NpuStatus::Unknown;
#endif
}

}  // namespace mtb

#if defined(MTB_NPU_DXCORE_AVAILABLE)
  #undef MTB_NPU_DXCORE_AVAILABLE
#endif
