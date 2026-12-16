#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>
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
    bool initialized_{false};
    bool pending_temporal_reset_{false};
    ProviderConfig config_{};
    CompatibilityReport compatibility_{};
    ProviderTelemetry telemetry_{};
    CpuUpscaleHook cpu_fallback_hook_{};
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
