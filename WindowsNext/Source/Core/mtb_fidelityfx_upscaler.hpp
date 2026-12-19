#pragma once

// Opt-in binding of MTB LSR Pro to the AMD FSR(TM) / FidelityFX SDK 2.x
// upscaler (CMake: -DMTB_ENABLE_FIDELITYFX_SDK=ON -DMTB_FIDELITYFX_SDK_DIR=...).
//
//  * The SDK's signed loader, amd_fidelityfx_loader_dx12.dll, is loaded at run
//    time from the application folder or System32 only (never the current
//    folder). It loads amd_fidelityfx_upscaler_dx12.dll, which holds FSR 4 and
//    the earlier FSR 3/2 providers. A missing DLL means "not available", and
//    MTB LSR Pro keeps its CPU path.
//  * Which upscaler runs is what the runtime itself reports after creating
//    the context (ffxQueryGetProviderVersion). MtbLsrProProvider turns that
//    name into a backend: FSR 4.x is reported only when the runtime says 4.x,
//    FSR 3.x/2.x otherwise; nothing is inferred from the adapter.
//  * The context is destroyed only after the GPU queue that used it has
//    passed a fence signalled after the last dispatch.
//
// Dispatch contract: colour, depth and motion vectors in a shader-readable
// state (PIXEL_SHADER_RESOURCE | NON_PIXEL_SHADER_RESOURCE), output in
// UNORDERED_ACCESS, all recorded into params.resources.command_list, which
// the caller executes on the queue given here.

#include "mtb_fsr_provider.hpp"

#include <memory>
#include <string>
#include <vector>

namespace mtb::lsr {

// True when this build includes the SDK headers (MTB_ENABLE_FIDELITYFX_SDK).
[[nodiscard]] bool fidelityfx_sdk_compiled() noexcept;

#if MTB_FSR_HAS_WIN32_D3D12
// A runtime bound to this device and queue, or the reason it is unavailable:
// built without the SDK, the loader DLL is missing or has no entry points.
[[nodiscard]] Result<std::unique_ptr<GpuUpscalerRuntime>> make_fidelityfx_upscaler_runtime(
    ID3D12Device* device, ID3D12CommandQueue* queue);

// The upscaler versions the runtime offers for this device, by name, as the
// runtime lists them (driver-provided ones end in " *"). For diagnostics.
[[nodiscard]] Result<std::vector<std::string>> fidelityfx_upscaler_versions(ID3D12Device* device);
#endif

} // namespace mtb::lsr
