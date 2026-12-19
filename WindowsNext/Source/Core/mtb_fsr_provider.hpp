#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <wrl/client.h>
#define MTB_FSR_HAS_WIN32_D3D12 1
#else
#define MTB_FSR_HAS_WIN32_D3D12 0
#endif

namespace mtb::lsr {

// Requested target, not proof that the official SDK is available.
inline constexpr std::uint32_t kVendorIdAmd = 0x1002;
inline constexpr std::uint32_t kTargetFsrMajor = 4;
inline constexpr std::uint32_t kTargetFsrMinor = 1;
inline constexpr std::uint32_t kTargetFsrPatch = 2;
inline constexpr std::uint32_t kTargetFsrSdkBundleMajor = 2;
inline constexpr std::uint32_t kTargetFsrSdkBundleMinor = 4;

enum class LsrErrorCode : std::uint32_t {
    None = 0, InvalidArgument, InvalidState, NullDeviceOrQueue,
    NullResource, UnsupportedResolution, SdkNotAvailable,
    InitializationFailed, DispatchFailed
};

struct LsrError {
    LsrErrorCode code{LsrErrorCode::None};
    long hresult{0};
    std::string message{};
    [[nodiscard]] bool ok() const noexcept { return code == LsrErrorCode::None; }
};

// One stable C++17/C++20 interface; never select std::expected by header
// presence. The same result representation is used in every language mode.
template<class T>
class Result {
public:
    static Result make_value(T value) {
        return Result(std::in_place_index<0>, std::move(value));
    }
    static Result make_error(LsrError error) {
        return Result(std::in_place_index<1>, std::move(error));
    }
    [[nodiscard]] bool has_value() const noexcept { return data_.index() == 0; }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] T& value() & { return std::get<0>(data_); }
    [[nodiscard]] const T& value() const& { return std::get<0>(data_); }
    [[nodiscard]] T&& value() && { return std::get<0>(std::move(data_)); }
    [[nodiscard]] const LsrError& error() const& { return std::get<1>(data_); }
private:
    template<std::size_t I, class U>
    explicit Result(std::in_place_index_t<I> tag, U&& v)
        : data_(tag, std::forward<U>(v)) {}
    std::variant<T, LsrError> data_;
};

template<>
class Result<void> {
public:
    Result() = default;
    static Result make_value() { return {}; }
    static Result make_error(LsrError error) {
        Result result;
        result.error_ = std::move(error);
        return result;
    }
    [[nodiscard]] bool has_value() const noexcept { return !error_.has_value(); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] const LsrError& error() const& { return error_.value(); }
private:
    std::optional<LsrError> error_{};
};

enum class GpuCategory : std::uint8_t {
    Unknown = 0, AmdDiscrete, AmdIntegrated, NonAmdOrSoftware
};
enum class ActiveUpscaleBackend : std::uint8_t {
    None = 0, Fsr4_1_2_Ml, FsrEarlierAnalyticalFallback, CpuUpscaleFallback
};
enum class QualityMode : std::uint8_t {
    Native = 0, Quality, Balanced, Performance, UltraPerformance
};

struct Resolution2D {
    std::uint32_t width{0};
    std::uint32_t height{0};
    [[nodiscard]] constexpr bool valid() const noexcept { return width && height; }
    [[nodiscard]] constexpr bool operator==(const Resolution2D& rhs) const noexcept {
        return width == rhs.width && height == rhs.height;
    }
    [[nodiscard]] constexpr bool operator!=(const Resolution2D& rhs) const noexcept {
        return !(*this == rhs);
    }
};
struct JitterOffset { float x{0.0f}; float y{0.0f}; };

struct AdapterProfile {
    std::wstring description{};
    std::uint32_t vendor_id{0};
    std::uint32_t device_id{0};
    std::uint64_t dedicated_vram_bytes{0};
    std::uint64_t shared_system_ram_bytes{0};
    bool is_software{false};
    bool supports_shader_model_6_6{false};
    bool supports_fp8_or_int8_ml{false};
    // Populate only after verified architecture query. No VRAM-size heuristic.
    std::optional<bool> is_uma{};
};

struct CompatibilityReport {
    GpuCategory gpu_category{GpuCategory::Unknown};
    ActiveUpscaleBackend recommended_backend{ActiveUpscaleBackend::None};
    bool fsr_4_1_2_eligible{false};
    bool uses_optimized_igpu_model{false};
    bool sdk_headers_compiled{false};
    std::vector<QualityMode> supported_modes{};
    std::string rationale{};
};

struct ProviderConfig {
    Resolution2D max_render_resolution{2560, 1440};
    Resolution2D output_resolution{3840, 2160};
    QualityMode quality_mode{QualityMode::Quality};
    bool allow_dynamic_resolution{true};
    bool inverted_depth{true};
    bool hdr_input_linear{true};
    bool enable_earlier_fsr_fallback{true};
    bool enable_cpu_fallback{true};
    float sharpness{0.25f};
};

struct FrameResources {
#if MTB_FSR_HAS_WIN32_D3D12
    ID3D12GraphicsCommandList* command_list{nullptr};
    ID3D12Resource* unresolved_color{nullptr};
    ID3D12Resource* depth_buffer{nullptr};
    ID3D12Resource* motion_vectors{nullptr};
    ID3D12Resource* output_color{nullptr};
    ID3D12Resource* reactive_mask{nullptr};
    ID3D12Resource* transparency_mask{nullptr};
    ID3D12Resource* exposure_texture{nullptr};
#else
    void* command_list{nullptr};
    void* unresolved_color{nullptr};
    void* depth_buffer{nullptr};
    void* motion_vectors{nullptr};
    void* output_color{nullptr};
    void* reactive_mask{nullptr};
    void* transparency_mask{nullptr};
    void* exposure_texture{nullptr};
#endif
};
struct FrameDispatchParams {
    Resolution2D render_resolution{};
    Resolution2D output_resolution{};
    JitterOffset jitter{};
    float exposure_value{1.0f};
    float delta_time_ms{16.666f};
    bool reset_temporal_history{false};
    FrameResources resources{};
    // Camera facts an SDK upscaler needs (ffxDispatchDescUpscale). The motion
    // vector scale converts the motion vectors to pixels: {1,1} when they are
    // already in pixels, the render size when they are in UV space.
    JitterOffset motion_vector_scale{1.0f, 1.0f};
    float camera_near{0.1f};
    float camera_far{1000.0f};
    float camera_fov_vertical_radians{1.0471976f};
    float view_space_to_meters{1.0f};
};
struct ProviderTelemetry {
    ActiveUpscaleBackend active_backend{ActiveUpscaleBackend::None};
    QualityMode active_mode{QualityMode::Quality};
    Resolution2D current_render_resolution{};
    Resolution2D current_output_resolution{};
    std::uint64_t dispatch_count{0};
    std::uint64_t temporal_resets{0};
    std::uint64_t resize_events{0};
    bool sdk_runtime_bound{false};
    // The SDK runtime's own provider version name (ffxQueryGetProviderVersion),
    // e.g. "FSR 3.1.6" or "FSR 4.1.2 *" (driver-provided). Empty unless bound.
    std::string sdk_provider_version{};
};

// What an SDK provider version name says, e.g. "3.1.6" (as the SDK 2.4.0
// runtime reports it), "FSR 4.1.2" or "FSR 4.1.2 *" (the trailing star marks
// a driver-provided version). Anything that does not read as
// "[FSR ]<major>.<minor>[.<patch>][ *]" is not valid.
struct FsrProviderVersion {
    bool valid{false};
    std::uint32_t major{0};
    std::uint32_t minor{0};
    std::uint32_t patch{0};
    bool driver_provided{false};
};
[[nodiscard]] FsrProviderVersion parse_fsr_provider_version(std::string_view name) noexcept;
// FSR 4.x is the ML upscaler; FSR 3.x and 2.x are the analytical ones.
// Anything else (including an unreadable name) is None: never reported as FSR.
[[nodiscard]] ActiveUpscaleBackend classify_fsr_provider_version(std::string_view name) noexcept;

// What a GPU upscaler runtime reports after creating its context. The
// provider decides the backend from the version name itself; a backend cannot
// claim one.
struct GpuUpscalerRuntimeInfo {
    std::string provider_version_name{};
    std::uint64_t provider_version_id{0};
};

// A real GPU upscaler runtime (the FidelityFX SDK binding on Windows; test
// doubles in tests). Owned and driven by MtbLsrProProvider on its render
// thread only.
class GpuUpscalerRuntime {
public:
    virtual ~GpuUpscalerRuntime() = default;
    // Creates (or recreates) the runtime context for this configuration and
    // returns what the runtime says it is running.
    [[nodiscard]] virtual Result<GpuUpscalerRuntimeInfo> create(const ProviderConfig& config) = 0;
    // Records the upscale into params.resources.command_list.
    [[nodiscard]] virtual Result<void> dispatch(const ProviderConfig& config,
                                                const FrameDispatchParams& params) = 0;
    // Releases the context once the GPU no longer uses it. Safe to repeat.
    virtual void destroy() noexcept = 0;
};

// Host owns real CPU buffers/readback/upload and must return success only
// after producing output. No default no-op; no opaque GPU pointer dereference.
using CpuUpscaleHook = std::function<Result<void>(
    const ProviderConfig&, const FrameDispatchParams&)>;

[[nodiscard]] CompatibilityReport evaluate_lsr_compatibility(
    const AdapterProfile& profile, bool allow_earlier_fsr_fallback = true,
    bool allow_cpu_fallback = true);
[[nodiscard]] float quality_scale_factor(QualityMode mode) noexcept;
[[nodiscard]] Resolution2D compute_render_resolution(
    Resolution2D output_res, QualityMode mode) noexcept;

// Single render-thread owner; callbacks must not reenter or move the provider.
class MtbLsrProProvider {
public:
    MtbLsrProProvider() noexcept = default;
    explicit MtbLsrProProvider(CpuUpscaleHook hook);
    ~MtbLsrProProvider() = default;
    MtbLsrProProvider(const MtbLsrProProvider&) = delete;
    MtbLsrProProvider& operator=(const MtbLsrProProvider&) = delete;
    MtbLsrProProvider(MtbLsrProProvider&& other) noexcept;
    MtbLsrProProvider& operator=(MtbLsrProProvider&& other) noexcept;

#if MTB_FSR_HAS_WIN32_D3D12
    [[nodiscard]] Result<void> initialize(ID3D12Device* device,
        ID3D12CommandQueue* graphics_queue, const AdapterProfile& profile,
        const ProviderConfig& config);
#endif
    [[nodiscard]] Result<void> initialize_with_profile(
        const AdapterProfile& profile, const ProviderConfig& config);
    [[nodiscard]] Result<void> set_quality_mode(QualityMode mode);
    [[nodiscard]] Result<void> resize_output(Resolution2D output, Resolution2D max_render);
    void request_temporal_reset() noexcept;
    // Gives the provider a GPU upscaler runtime to try first at the next
    // initialize. Refused while initialized. A software adapter never uses
    // it; a runtime whose version name is not FSR 4.x, 3.x or 2.x is
    // destroyed and the CPU path is used (when allowed).
    [[nodiscard]] Result<void> set_gpu_runtime(std::unique_ptr<GpuUpscalerRuntime> runtime);
    [[nodiscard]] bool has_gpu_runtime() const noexcept { return static_cast<bool>(gpu_runtime_); }
    [[nodiscard]] Result<void> dispatch(const FrameDispatchParams& params);
    void shutdown() noexcept;

    [[nodiscard]] bool initialized() const noexcept { return initialized_; }
    [[nodiscard]] ActiveUpscaleBackend active_backend() const noexcept {
        return telemetry_.active_backend;
    }
    [[nodiscard]] const ProviderTelemetry& telemetry() const noexcept { return telemetry_; }
    [[nodiscard]] const CompatibilityReport& compatibility() const noexcept {
        return compatibility_;
    }
private:
    [[nodiscard]] static Result<void> validate_config(const ProviderConfig& cfg);
    [[nodiscard]] Result<void> validate_dispatch(const FrameDispatchParams& params) const;
    // Tries the GPU runtime; on success returns its backend, otherwise None
    // and the reason in *why.
    [[nodiscard]] ActiveUpscaleBackend try_gpu_runtime(const AdapterProfile& profile,
        const ProviderConfig& config, std::string& version, std::string& why);
    [[nodiscard]] bool gpu_backend_active() const noexcept {
        return telemetry_.active_backend == ActiveUpscaleBackend::Fsr4_1_2_Ml ||
               telemetry_.active_backend == ActiveUpscaleBackend::FsrEarlierAnalyticalFallback;
    }
    bool initialized_{false};
    bool pending_temporal_reset_{false};
    ProviderConfig config_{};
    CompatibilityReport compatibility_{};
    ProviderTelemetry telemetry_{};
    CpuUpscaleHook cpu_fallback_hook_{};
    std::unique_ptr<GpuUpscalerRuntime> gpu_runtime_{};
    bool is_software_adapter_{false};
#if MTB_FSR_HAS_WIN32_D3D12
    Microsoft::WRL::ComPtr<ID3D12Device> device_{};
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> graphics_queue_{};
#endif
};

[[nodiscard]] std::string_view to_string(QualityMode mode) noexcept;
[[nodiscard]] std::string_view to_string(ActiveUpscaleBackend backend) noexcept;
[[nodiscard]] std::string_view to_string(GpuCategory category) noexcept;
[[nodiscard]] std::string_view to_string(LsrErrorCode code) noexcept;

} // namespace mtb::lsr
