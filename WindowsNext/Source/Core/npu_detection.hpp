#pragma once
#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if __has_include(<dxcore.h>)
#include <dxcore.h>
#include <wrl/client.h>
#endif
#endif

namespace mtb {
enum class NpuStatus { Unknown, NotDetected, Detected };

inline NpuStatus detect_npu() noexcept {
#if defined(_WIN32) && defined(MTB_ENABLE_DXCORE_NPU) && __has_include(<dxcore.h>)
  Microsoft::WRL::ComPtr<IDXCoreAdapterFactory> factory;
  if (FAILED(DXCoreCreateAdapterFactory(IID_PPV_ARGS(factory.GetAddressOf()))))
    return NpuStatus::Unknown;
  Microsoft::WRL::ComPtr<IDXCoreAdapterList> list;
  const GUID attribute = DXCORE_ADAPTER_ATTRIBUTE_D3D12_GENERIC_ML;
  if (FAILED(factory->CreateAdapterList(1, &attribute, IID_PPV_ARGS(list.GetAddressOf()))))
    return NpuStatus::Unknown;
  for (std::uint32_t i = 0; i < list->GetAdapterCount(); ++i) {
    Microsoft::WRL::ComPtr<IDXCoreAdapter> adapter;
    if (FAILED(list->GetAdapter(i, IID_PPV_ARGS(adapter.GetAddressOf()))))
      return NpuStatus::Unknown;
    bool hardware = false;
    if (FAILED(adapter->GetProperty(DXCoreAdapterProperty::IsHardware, &hardware)))
      return NpuStatus::Unknown;
    if (hardware && !adapter->IsAttributeSupported(DXCORE_ADAPTER_ATTRIBUTE_D3D12_GRAPHICS))
      return NpuStatus::Detected;
  }
  return NpuStatus::NotDetected;
#elif defined(_WIN32)
  return NpuStatus::Unknown;
#else
  // No detector is compiled for this platform; absence of evidence is not absence of hardware.
  return NpuStatus::Unknown;
#endif
}
} // namespace mtb
