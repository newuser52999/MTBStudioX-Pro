#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mtb::physics::hip_adapter {

inline constexpr std::uint32_t kRecommendedBlockThreads=256u;
enum class PhysicsExecutionPath : std::uint8_t { None, HipGfx1150, HipGenericAmd, CpuReferenceFallback, SimulatedDevice };
enum class WavefrontMode : std::uint32_t { Unknown=0, Wave32=32, Wave64=64 };
enum class PhysicsErrorCode : std::uint32_t {
    None, InvalidArgument, InvalidState, InvalidStepParameters, HipUnavailable,
    DeviceFailure, CapacityExceeded, AllocationFailed, InvalidOutput
};
struct PhysicsError { PhysicsErrorCode code{PhysicsErrorCode::None}; std::string message{}; int native_code{0}; };
template<class T> class Result {
public:
    static Result make_value(T value) { Result r; r.storage_.template emplace<T>(std::move(value)); return r; }
    static Result make_error(PhysicsError e) { Result r; r.error_=std::move(e); return r; }
    [[nodiscard]] bool has_value() const noexcept { return std::holds_alternative<T>(storage_); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] T& value() & { return std::get<T>(storage_); }
    [[nodiscard]] const T& value() const& { return std::get<T>(storage_); }
    [[nodiscard]] T&& value() && { return std::move(std::get<T>(storage_)); }
    [[nodiscard]] const PhysicsError& error() const noexcept { return error_; }
private:
    std::variant<std::monostate,T> storage_{};
    PhysicsError error_{};
};
template<> class Result<void> {
public:
    static Result make_value() { Result r; r.ok_=true; return r; }
    static Result make_error(PhysicsError e) { Result r; r.error_=std::move(e); return r; }
    [[nodiscard]] bool has_value() const noexcept { return ok_; }
    [[nodiscard]] explicit operator bool() const noexcept { return ok_; }
    [[nodiscard]] const PhysicsError& error() const noexcept { return error_; }
private:
    bool ok_{false};
    PhysicsError error_{};
};

struct Vec3f { float x{0},y{0},z{0}; [[nodiscard]] bool finite() const noexcept; };
struct ParticleState { Vec3f position{},velocity{}; float inverse_mass{1},radius{0.25f}; };
struct Aabb3f { Vec3f min_pt{},max_pt{}; };
struct BroadPhasePair {
    std::uint32_t body_a{0},body_b{0};
    [[nodiscard]] constexpr bool operator==(const BroadPhasePair& b) const noexcept {
        return body_a==b.body_a && body_b==b.body_b;
    }
};
struct IntegrationParams { float dt_sec{1.0f/60.0f}; Vec3f gravity{0,-9.81f,0}; float linear_damping{0.995f}; };
struct PhysicsLimits {
    std::uint32_t max_particles{1024u*1024u};
    std::uint32_t max_candidate_pairs{8u*1024u*1024u}; // worst-case N*(N-1)/2 preflight
    std::uint32_t max_output_pairs{1024u*1024u};       // bounds output memory
};
struct AdapterConfig {
    int preferred_device_index{0};
    bool prefer_hip{true},allow_cpu_fallback{true},require_gfx1150{false};
    PhysicsLimits limits{};
};
struct WavefrontCompatibilityReport {
    WavefrontMode hardware_wave_mode{WavefrontMode::Unknown};
    std::uint32_t block_threads{kRecommendedBlockThreads};
    bool wave32_compatible{false},wave64_compatible{false};
};
[[nodiscard]] constexpr WavefrontCompatibilityReport evaluate_wavefront_compatibility(
    int reported_warp_size,std::uint32_t block_threads=kRecommendedBlockThreads) noexcept {
    return {reported_warp_size==32?WavefrontMode::Wave32:
        reported_warp_size==64?WavefrontMode::Wave64:WavefrontMode::Unknown,
        block_threads,block_threads>0 && block_threads<=1024 && block_threads%32==0,
        block_threads>0 && block_threads<=1024 && block_threads%64==0};
}
struct PhysicsFrameStepReport {
    // Routes used by the two successful suboperations. These can differ.
    PhysicsExecutionPath integration_path{PhysicsExecutionPath::None};
    PhysicsExecutionPath broadphase_path{PhysicsExecutionPath::None};
};

struct PhysicsAdapterTelemetry {
    bool initialized{false},hip_sdk_compiled{false};
    PhysicsExecutionPath active_path{PhysicsExecutionPath::None}; // available device route
    PhysicsExecutionPath last_execution_path{PhysicsExecutionPath::None}; // last successful suboperation; None on failed/empty public workload
    int device_index{-1};
    std::string device_name{},gcn_arch_name{};
    WavefrontCompatibilityReport wavefront{};
    std::uint64_t integration_steps{0},broadphase_queries{0},cpu_fallback_steps{0},
        hip_operations{0},simulated_operations{0},device_failures{0};
    // Suboperation counters above include successful work later rolled back.
    std::uint64_t committed_frame_steps{0},rolled_back_frame_steps{0};
};

[[nodiscard]] Result<void> integrate_particles_cpu_reference(
    std::vector<ParticleState>&,const IntegrationParams&,const PhysicsLimits& limits={});
// Inclusive AABB overlap, including zero-width/touching bounds. Canonical
// complete pairs or an error; no partial output. Adaptive CPU sweep retains
// the worst-case comparison preflight and falls back to ID-order brute force.
[[nodiscard]] Result<std::vector<BroadPhasePair>> broadphase_collide_cpu_reference(
    const std::vector<Aabb3f>&,const PhysicsLimits& limits={});

// Executor must not mutate input, retain references, or publish state itself.
// It must complete its work before returning. Explicit simulation never
// counts as real HIP hardware. The adapter verifies exact broadphase set
// completeness on CPU before committing any device output, even in strict
// device mode (validation is not permission to execute CPU fallback).
class PhysicsDeviceExecutor {
public:
    virtual ~PhysicsDeviceExecutor()=default;
    virtual Result<std::vector<ParticleState>> integrate(
        const std::vector<ParticleState>&,const IntegrationParams&)=0;
    virtual Result<std::vector<BroadPhasePair>> broadphase(
        const std::vector<Aabb3f>&,std::uint32_t output_cap)=0;
};

class MtbxHipPhysicsAdapter {
public:
    MtbxHipPhysicsAdapter()=default;
    MtbxHipPhysicsAdapter(const MtbxHipPhysicsAdapter&)=delete;
    MtbxHipPhysicsAdapter& operator=(const MtbxHipPhysicsAdapter&)=delete;
    [[nodiscard]] Result<void> initialize(const AdapterConfig&);
    [[nodiscard]] Result<void> initialize_simulated(const AdapterConfig&,std::unique_ptr<PhysicsDeviceExecutor>);
    void shutdown() noexcept;
    [[nodiscard]] Result<void> step_particles(std::vector<ParticleState>&,const IntegrationParams&);
    [[nodiscard]] Result<std::vector<BroadPhasePair>> detect_broadphase_pairs(const std::vector<Aabb3f>&);
    // A single transaction: advance particles, derive post-step sphere AABBs,
    // then generate pairs. Neither caller vector changes on failure.
    // Discrete broadphase only, no swept bounds or contact resolution.
    [[nodiscard]] Result<PhysicsFrameStepReport> step_frame(
        std::vector<ParticleState>&,const IntegrationParams&,std::vector<BroadPhasePair>&);
    [[nodiscard]] bool is_initialized() const noexcept { return telemetry_.initialized; }
    [[nodiscard]] const PhysicsAdapterTelemetry& telemetry() const noexcept { return telemetry_; }
private:
    void record_success(PhysicsExecutionPath,bool integration) noexcept;
    AdapterConfig config_{};
    PhysicsAdapterTelemetry telemetry_{};
    std::unique_ptr<PhysicsDeviceExecutor> device_{};
};

#if defined(MTB_HAS_HIP_RUNTIME)
// Implemented in mtb_mtbx_hip_physics_native.hip, linked only by HIP-enabled builds.
[[nodiscard]] Result<std::unique_ptr<PhysicsDeviceExecutor>> make_native_physics_executor(
    const AdapterConfig&,PhysicsAdapterTelemetry&);
#endif
} // namespace mtb::physics::hip_adapter
