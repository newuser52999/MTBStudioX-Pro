#include "mtb_fidelityfx_upscaler.hpp"

#if MTB_FSR_HAS_WIN32_D3D12 && defined(MTB_ENABLE_FIDELITYFX_SDK) && MTB_ENABLE_FIDELITYFX_SDK
#define MTB_FFX_BOUND 1
#include <windows.h>
#include <ffx_api.h>
#include <ffx_api_types.h>
#include <dx12/ffx_api_dx12.h>
#include <ffx_upscale.h>
#else
#define MTB_FFX_BOUND 0
#endif

#include <utility>

namespace mtb::lsr {

bool fidelityfx_sdk_compiled() noexcept { return MTB_FFX_BOUND != 0; }

#if MTB_FSR_HAS_WIN32_D3D12
namespace {
template<class T>
Result<T> ffx_fail(LsrErrorCode code, std::string message, long hr = 0) {
    return Result<T>::make_error({code, hr, std::move(message)});
}
} // namespace
#endif

#if MTB_FFX_BOUND
namespace {

const char* return_code_name(ffxReturnCode_t code) noexcept {
    switch (code) {
        case FFX_API_RETURN_OK: return "OK";
        case FFX_API_RETURN_ERROR: return "error";
        case FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE: return "unknown descriptor type";
        case FFX_API_RETURN_ERROR_RUNTIME_ERROR: return "runtime error";
        case FFX_API_RETURN_NO_PROVIDER: return "no provider";
        case FFX_API_RETURN_ERROR_MEMORY: return "out of memory";
        case FFX_API_RETURN_ERROR_PARAMETER: return "invalid parameter";
        case FFX_API_RETURN_PROVIDER_NO_SUPPORT_NEW_DESCTYPE: return "provider too old for this descriptor";
        default: return "unknown return code";
    }
}

// The loader module and its five entry points. Shared by the runtime so the
// DLL stays loaded until the last context is gone.
struct FfxLoader {
    HMODULE module{nullptr};
    PfnFfxCreateContext create{nullptr};
    PfnFfxDestroyContext destroy{nullptr};
    PfnFfxConfigure configure{nullptr};
    PfnFfxQuery query{nullptr};
    PfnFfxDispatch dispatch{nullptr};
    ~FfxLoader() { if (module) FreeLibrary(module); }
};

Result<std::shared_ptr<FfxLoader>> load_ffx() {
    auto loader = std::make_shared<FfxLoader>();
    // Application folder and System32 only: never the current directory.
    loader->module = LoadLibraryExW(L"amd_fidelityfx_loader_dx12.dll", nullptr,
                                    LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!loader->module)
        return ffx_fail<std::shared_ptr<FfxLoader>>(LsrErrorCode::SdkNotAvailable,
            "amd_fidelityfx_loader_dx12.dll was not found next to the application.",
            static_cast<long>(GetLastError()));
    auto proc = [&](const char* name) { return GetProcAddress(loader->module, name); };
    loader->create = reinterpret_cast<PfnFfxCreateContext>(proc("ffxCreateContext"));
    loader->destroy = reinterpret_cast<PfnFfxDestroyContext>(proc("ffxDestroyContext"));
    loader->configure = reinterpret_cast<PfnFfxConfigure>(proc("ffxConfigure"));
    loader->query = reinterpret_cast<PfnFfxQuery>(proc("ffxQuery"));
    loader->dispatch = reinterpret_cast<PfnFfxDispatch>(proc("ffxDispatch"));
    if (!loader->create || !loader->destroy || !loader->configure || !loader->query || !loader->dispatch)
        return ffx_fail<std::shared_ptr<FfxLoader>>(LsrErrorCode::SdkNotAvailable,
            "amd_fidelityfx_loader_dx12.dll lacks the FSR API entry points.");
    return Result<std::shared_ptr<FfxLoader>>::make_value(std::move(loader));
}

FfxApiDimensions2D dims(Resolution2D r) noexcept { return {r.width, r.height}; }

class FidelityFxUpscalerRuntime final : public GpuUpscalerRuntime {
public:
    FidelityFxUpscalerRuntime(std::shared_ptr<FfxLoader> loader, ID3D12Device* device,
                              ID3D12CommandQueue* queue, Microsoft::WRL::ComPtr<ID3D12Fence> fence)
        : loader_(std::move(loader)), device_(device), queue_(queue), fence_(std::move(fence)) {}
    ~FidelityFxUpscalerRuntime() override { destroy(); }

    Result<GpuUpscalerRuntimeInfo> create(const ProviderConfig& config) override {
        destroy();
        ffxCreateBackendDX12Desc backend{};
        backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
        backend.device = device_.Get();
        ffxCreateContextDescUpscaleVersion version{};
        version.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
        version.version = FFX_UPSCALER_VERSION;
        backend.header.pNext = &version.header;
        ffxCreateContextDescUpscale desc{};
        desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
        desc.header.pNext = &backend.header;
        desc.flags = 0;
        if (config.inverted_depth) desc.flags |= FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
        if (config.allow_dynamic_resolution) desc.flags |= FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
        if (config.hdr_input_linear) desc.flags |= FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE;
        else desc.flags |= FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE;
        desc.maxRenderSize = dims(config.max_render_resolution);
        desc.maxUpscaleSize = dims(config.output_resolution);
        desc.fpMessage = nullptr;
        ffxContext context = nullptr;
        const auto rc = loader_->create(&context, &desc.header, nullptr);
        if (rc != FFX_API_RETURN_OK || !context)
            return ffx_fail<GpuUpscalerRuntimeInfo>(LsrErrorCode::InitializationFailed,
                std::string("ffxCreateContext(upscale) failed: ") + return_code_name(rc), static_cast<long>(rc));
        context_ = context;
        ffxQueryGetProviderVersion provider{};
        provider.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
        const auto qrc = loader_->query(&context_, &provider.header);
        GpuUpscalerRuntimeInfo info{};
        if (qrc == FFX_API_RETURN_OK && provider.versionName) {
            // Copy now: the SDK may reuse the name's storage on a later query.
            info.provider_version_name = provider.versionName;
            info.provider_version_id = provider.versionId;
        }
        if (info.provider_version_name.empty()) {
            destroy();
            return ffx_fail<GpuUpscalerRuntimeInfo>(LsrErrorCode::InitializationFailed,
                std::string("The FSR runtime did not report its provider version: ") + return_code_name(qrc),
                static_cast<long>(qrc));
        }
        return Result<GpuUpscalerRuntimeInfo>::make_value(std::move(info));
    }

    Result<void> dispatch(const ProviderConfig& config, const FrameDispatchParams& p) override {
        if (!context_) return Result<void>::make_error({LsrErrorCode::InvalidState, 0, "No FSR context."});
        const auto& r = p.resources;
        ffxDispatchDescUpscale d{};
        d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
        d.commandList = r.command_list;
        const uint32_t read = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
        d.color = ffxApiGetResourceDX12(r.unresolved_color, read);
        d.depth = ffxApiGetResourceDX12(r.depth_buffer, read);
        d.motionVectors = ffxApiGetResourceDX12(r.motion_vectors, read);
        d.exposure = ffxApiGetResourceDX12(r.exposure_texture, read);
        d.reactive = ffxApiGetResourceDX12(r.reactive_mask, read);
        d.transparencyAndComposition = ffxApiGetResourceDX12(r.transparency_mask, read);
        d.output = ffxApiGetResourceDX12(r.output_color, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        d.jitterOffset = {p.jitter.x, p.jitter.y};
        d.motionVectorScale = {p.motion_vector_scale.x, p.motion_vector_scale.y};
        d.renderSize = dims(p.render_resolution);
        d.upscaleSize = dims(p.output_resolution);
        d.enableSharpening = config.sharpness > 0.0f;
        d.sharpness = config.sharpness;
        d.frameTimeDelta = p.delta_time_ms;
        d.preExposure = p.exposure_value;
        d.reset = p.reset_temporal_history;
        d.cameraNear = p.camera_near;
        d.cameraFar = p.camera_far;
        d.cameraFovAngleVertical = p.camera_fov_vertical_radians;
        d.viewSpaceToMetersFactor = p.view_space_to_meters;
        d.flags = config.hdr_input_linear ? 0u : static_cast<uint32_t>(FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB);
        const auto rc = loader_->dispatch(&context_, &d.header);
        if (rc != FFX_API_RETURN_OK)
            return Result<void>::make_error({LsrErrorCode::DispatchFailed, static_cast<long>(rc),
                std::string("ffxDispatch(upscale) failed: ") + return_code_name(rc)});
        dispatched_since_fence_ = true;
        return {};
    }

    void destroy() noexcept override {
        if (!context_) return;
        // The caller may still have the last dispatch in flight: wait for the
        // queue to pass a fence signalled now, then release the context.
        if (dispatched_since_fence_ && queue_ && fence_) {
            const UINT64 value = ++fence_value_;
            if (SUCCEEDED(queue_->Signal(fence_.Get(), value)) && fence_->GetCompletedValue() < value)
                fence_->SetEventOnCompletion(value, nullptr);   // blocks until reached (or device removed)
        }
        loader_->destroy(&context_, nullptr);
        context_ = nullptr;
        dispatched_since_fence_ = false;
    }

private:
    std::shared_ptr<FfxLoader> loader_;
    Microsoft::WRL::ComPtr<ID3D12Device> device_;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue_;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
    UINT64 fence_value_{0};
    ffxContext context_{nullptr};
    bool dispatched_since_fence_{false};
};

} // namespace

Result<std::unique_ptr<GpuUpscalerRuntime>> make_fidelityfx_upscaler_runtime(
    ID3D12Device* device, ID3D12CommandQueue* queue) {
    using R = Result<std::unique_ptr<GpuUpscalerRuntime>>;
    if (!device || !queue) return ffx_fail<std::unique_ptr<GpuUpscalerRuntime>>(
        LsrErrorCode::NullDeviceOrQueue, "Device and queue are required.");
    auto loader = load_ffx();
    if (!loader) return R::make_error(loader.error());
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    const HRESULT hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf()));
    if (FAILED(hr)) return ffx_fail<std::unique_ptr<GpuUpscalerRuntime>>(
        LsrErrorCode::InitializationFailed, "Could not create the FSR retirement fence.", hr);
    std::unique_ptr<GpuUpscalerRuntime> runtime =
        std::make_unique<FidelityFxUpscalerRuntime>(std::move(loader).value(), device, queue, std::move(fence));
    return R::make_value(std::move(runtime));
}

Result<std::vector<std::string>> fidelityfx_upscaler_versions(ID3D12Device* device) {
    using R = Result<std::vector<std::string>>;
    if (!device) return ffx_fail<std::vector<std::string>>(LsrErrorCode::NullDeviceOrQueue, "Device is required.");
    auto loader = load_ffx();
    if (!loader) return R::make_error(loader.error());
    auto& fn = *loader.value();
    ffxQueryDescGetVersions query{};
    query.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
    query.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    query.device = device;
    uint64_t count = 0;
    query.outputCount = &count;
    auto rc = fn.query(nullptr, &query.header);
    if (rc != FFX_API_RETURN_OK)
        return ffx_fail<std::vector<std::string>>(LsrErrorCode::SdkNotAvailable,
            std::string("ffxQuery(get versions) failed: ") + return_code_name(rc), static_cast<long>(rc));
    std::vector<uint64_t> ids(static_cast<std::size_t>(count));
    std::vector<const char*> names(static_cast<std::size_t>(count), nullptr);
    query.versionIds = ids.data();
    query.versionNames = names.data();
    rc = count ? fn.query(nullptr, &query.header) : FFX_API_RETURN_OK;
    if (rc != FFX_API_RETURN_OK)
        return ffx_fail<std::vector<std::string>>(LsrErrorCode::SdkNotAvailable,
            std::string("ffxQuery(get versions) failed: ") + return_code_name(rc), static_cast<long>(rc));
    std::vector<std::string> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(count) && i < names.size(); ++i)
        out.emplace_back(names[i] ? names[i] : "");
    return R::make_value(std::move(out));
}

#elif MTB_FSR_HAS_WIN32_D3D12

Result<std::unique_ptr<GpuUpscalerRuntime>> make_fidelityfx_upscaler_runtime(ID3D12Device*, ID3D12CommandQueue*) {
    return ffx_fail<std::unique_ptr<GpuUpscalerRuntime>>(LsrErrorCode::SdkNotAvailable,
        "Built without the FidelityFX SDK (MTB_ENABLE_FIDELITYFX_SDK=OFF).");
}
Result<std::vector<std::string>> fidelityfx_upscaler_versions(ID3D12Device*) {
    return ffx_fail<std::vector<std::string>>(LsrErrorCode::SdkNotAvailable,
        "Built without the FidelityFX SDK (MTB_ENABLE_FIDELITYFX_SDK=OFF).");
}

#endif

} // namespace mtb::lsr
