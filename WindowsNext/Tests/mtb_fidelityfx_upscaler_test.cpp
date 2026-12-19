// Windows only: the opt-in FidelityFX SDK binding against the real SDK
// runtime DLLs. CI runners have no GPU, so everything here runs on WARP and
// proves the binding's mechanics only; nothing printed here is an AMD
// hardware result.
//
//  * Built without the SDK: the factory says so (SdkNotAvailable).
//  * Built with it: the loader DLL loads, the runtime lists its upscaler
//    versions, a context is created and the runtime names its provider; if
//    the runtime accepts WARP, one upscale is recorded (executing it is
//    opt-in, see warp_dispatch) and the context is then destroyed.
//  * The LSR provider never uses the runtime on a software adapter, and the
//    session's probe skips it there.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_adapter_facts.hpp"
#include "../Source/Core/mtb_fidelityfx_upscaler.hpp"

#include <cstdio>
#include <string>

using Microsoft::WRL::ComPtr;
using namespace mtb::lsr;

static int failures = 0;
static void step(const char* what) { std::printf("  step: %s\n", what); std::fflush(stdout); }

// A crash inside the vendor runtime is reported as a failed step with its
// exception code instead of ending the test silently.
template<class F>
static bool guarded(const char* what, F&& f) {
    step(what);
#if defined(_MSC_VER)
    unsigned long code = 0;
    auto call = [&]() -> bool {
        __try { f(); return true; }
        __except (code = GetExceptionCode(), 1) { return false; }
    };
    if (!call()) {
        std::printf("FAILED: %s raised exception 0x%08lx\n", what, code);
        std::fflush(stdout);
        ++failures;
        return false;
    }
    return true;
#else
    f();
    return true;
#endif
}
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAILED: %s\n", what); ++failures; }
}

static ComPtr<ID3D12Resource> texture(ID3D12Device* device, DXGI_FORMAT format, UINT w, UINT h,
                                      D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = w;
    desc.Height = h;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = flags;
    ComPtr<ID3D12Resource> r;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                               IID_PPV_ARGS(r.GetAddressOf()))))
        return {};
    return r;
}

// One upscale 64x64 -> 128x128 on WARP, executed and waited for.
static void warp_dispatch(mtb::Dx12Device& warp, GpuUpscalerRuntime& runtime, const ProviderConfig& cfg) {
    ID3D12Device* device = warp.device();
    const auto read = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    auto color = texture(device, DXGI_FORMAT_R8G8B8A8_UNORM, 64, 64, D3D12_RESOURCE_FLAG_NONE, read);
    auto depth = texture(device, DXGI_FORMAT_R32_FLOAT, 64, 64, D3D12_RESOURCE_FLAG_NONE, read);
    auto motion = texture(device, DXGI_FORMAT_R16G16_FLOAT, 64, 64, D3D12_RESOURCE_FLAG_NONE, read);
    auto output = texture(device, DXGI_FORMAT_R8G8B8A8_UNORM, 128, 128,
                          D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    check(color && depth && motion && output, "WARP: test textures created");
    if (!(color && depth && motion && output)) return;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    check(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(allocator.GetAddressOf()))) &&
          SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                              IID_PPV_ARGS(list.GetAddressOf()))),
          "WARP: command list created");
    if (!list) return;
    FrameDispatchParams p{};
    p.render_resolution = {64, 64};
    p.output_resolution = {128, 128};
    p.reset_temporal_history = true;
    p.resources.command_list = list.Get();
    p.resources.unresolved_color = color.Get();
    p.resources.depth_buffer = depth.Get();
    p.resources.motion_vectors = motion.Get();
    p.resources.output_color = output.Get();
    step("record ffxDispatch(upscale)");
    const auto dispatched = runtime.dispatch(cfg, p);
    if (!dispatched) std::printf("  dispatch: %s\n", dispatched.error().message.c_str());
    check(static_cast<bool>(dispatched), "WARP: ffxDispatch(upscale) recorded");
    step("close the command list");
    check(SUCCEEDED(list->Close()), "WARP: command list closed");
    // Executing FSR 3.1.6's compute work on WARP crashed inside WARP's worker
    // threads on the CI runner (runs 50535076679, 50535548518), after
    // ffxDispatch had recorded successfully. Execution therefore needs a real
    // GPU and is opt-in here (MTB_TEST_FFX_EXECUTE=1).
    char flag[8] = {};
    if (GetEnvironmentVariableA("MTB_TEST_FFX_EXECUTE", flag, sizeof flag) == 0 || flag[0] != '1') {
        std::puts(dispatched ? "  ffxDispatch recorded on WARP; execution skipped (set MTB_TEST_FFX_EXECUTE=1 on a GPU)" : "");
        return;
    }
    step("execute on the queue");
    ID3D12CommandList* lists[] = {list.Get()};
    warp.queue()->ExecuteCommandLists(1, lists);
    ComPtr<ID3D12Fence> fence;
    check(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf()))), "fence");
    step("wait for the queue");
    if (fence && SUCCEEDED(warp.queue()->Signal(fence.Get(), 1)) && fence->GetCompletedValue() < 1)
        fence->SetEventOnCompletion(1, nullptr);
    check(device->GetDeviceRemovedReason() == S_OK, "device not removed after the upscale");
    std::puts(dispatched ? "  upscale 64x64 -> 128x128 executed" : "");
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    mtb::Dx12Device warp;
    if (!warp.start_warp()) { std::puts("WARP device unavailable; skipped"); return 0; }

    step("load amd_fidelityfx_loader_dx12.dll");
    auto runtime = make_fidelityfx_upscaler_runtime(warp.device(), warp.queue());
    check(!make_fidelityfx_upscaler_runtime(nullptr, warp.queue()), "null device refused");

    if (!fidelityfx_sdk_compiled()) {
        check(!runtime && runtime.error().code == LsrErrorCode::SdkNotAvailable,
              "without the SDK the factory reports SdkNotAvailable");
        std::puts(failures ? "mtb_fidelityfx_upscaler_test: FAILED"
                           : "mtb_fidelityfx_upscaler_test: passed (built without the FidelityFX SDK)");
        return failures ? 1 : 0;
    }

    if (!runtime) std::printf("  loader: %s\n", runtime.error().message.c_str());
    check(static_cast<bool>(runtime), "loader DLL loads and exports the FSR API");
    if (!runtime) { std::puts("mtb_fidelityfx_upscaler_test: FAILED"); return 1; }

    Result<std::vector<std::string>> versions =
        Result<std::vector<std::string>>::make_error({LsrErrorCode::SdkNotAvailable, 0, "not run"});
    guarded("ffxQuery(get versions) for WARP", [&] { versions = fidelityfx_upscaler_versions(warp.device()); });
    if (versions) {
        std::printf("  upscaler versions offered for WARP (%zu):", versions.value().size());
        for (const auto& v : versions.value()) std::printf(" [%s]", v.c_str());
        std::puts("");
    } else {
        std::printf("  version query: %s\n", versions.error().message.c_str());
    }

    ProviderConfig cfg{};
    cfg.output_resolution = {128, 128};
    cfg.max_render_resolution = {128, 128};
    cfg.quality_mode = QualityMode::Performance;
    cfg.hdr_input_linear = false;
    cfg.sharpness = 0.0f;
    Result<GpuUpscalerRuntimeInfo> created =
        Result<GpuUpscalerRuntimeInfo>::make_error({LsrErrorCode::InitializationFailed, 0, "not run"});
    const bool create_ok = guarded("ffxCreateContext(upscale) on WARP", [&] { created = runtime.value()->create(cfg); });
    if (!create_ok) {
        std::puts("mtb_fidelityfx_upscaler_test: FAILED (runtime crashed creating a context on WARP)");
        return 1;
    }
    if (created) {
        const auto& name = created.value().provider_version_name;
        const auto backend = classify_fsr_provider_version(name);
        std::printf("  WARP context: runtime reports provider '%s' (id 0x%llx) -> %s\n", name.c_str(),
                    static_cast<unsigned long long>(created.value().provider_version_id),
                    std::string(to_string(backend)).c_str());
        check(parse_fsr_provider_version(name).valid, "provider name reads as FSR <major>.<minor>");
        guarded("upscale on WARP", [&] { warp_dispatch(warp, *runtime.value(), cfg); });
    } else {
        // Allowed: the runtime may refuse a software device. Printed, not hidden.
        std::printf("  WARP context refused by the runtime: %s\n", created.error().message.c_str());
    }
    guarded("ffxDestroyContext", [&] {
        runtime.value()->destroy();
        runtime.value()->destroy();   // repeat is safe
    });

    // The provider never binds the SDK on a software adapter.
    MtbLsrProProvider provider([](const ProviderConfig&, const FrameDispatchParams&) { return Result<void>{}; });
    check(static_cast<bool>(provider.set_gpu_runtime(std::move(runtime).value())), "runtime handed to provider");
    AdapterProfile soft{};
    soft.vendor_id = 0x1414;
    soft.is_software = true;
    check(static_cast<bool>(provider.initialize(warp.device(), warp.queue(), soft, cfg)), "provider initialises");
    check(provider.active_backend() == ActiveUpscaleBackend::CpuUpscaleFallback &&
              !provider.telemetry().sdk_runtime_bound,
          "software adapter: CPU path, SDK not bound");

    // The session's probe skips a software (Microsoft) adapter entirely.
    const auto facts = mtb::graphics::query_adapter_facts(warp.device());
    auto again = make_fidelityfx_upscaler_runtime(warp.device(), warp.queue());
    const auto probe = mtb::graphics::probe_fsr_runtime(again ? again.value().get() : nullptr, facts, {128, 128});
    check(!probe.attempted && probe.backend == ActiveUpscaleBackend::None, "probe skipped on WARP");

    std::puts(failures ? "mtb_fidelityfx_upscaler_test: FAILED"
                       : "mtb_fidelityfx_upscaler_test: passed (WARP only; no AMD hardware result)");
    return failures ? 1 : 0;
}
