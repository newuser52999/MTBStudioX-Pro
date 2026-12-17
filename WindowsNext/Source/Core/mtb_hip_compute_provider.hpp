#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mtb::memory { class MtbUmaMemoryManager; }

namespace mtb::hip {

enum class ComputeBackend : std::uint8_t { None, HipDevice, CpuFallback, SimulatedDevice };
enum class HipErrorCode : std::uint32_t {
    None, InvalidArgument, InvalidState, SdkNotCompiled, NoCompatibleDevice,
    HipApiError, AllocationFailed, TransferFailed, SynchronizeFailed,
    ForeignBuffer, KernelMissing, CallbackFailed, ArithmeticOverflow, BudgetRejected, BudgetReleaseFailed
};
struct HipError {
    HipErrorCode code{HipErrorCode::None};
    int native_code{0};
    std::string message{};
};
template <typename T> class Result {
public:
    static Result make_value(T v) {
        Result r; r.storage_.template emplace<T>(std::move(v)); return r;
    }
    static Result make_error(HipError e) { Result r; r.error_=std::move(e); return r; }
    [[nodiscard]] bool has_value() const noexcept { return std::holds_alternative<T>(storage_); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] T& value() & { return std::get<T>(storage_); }
    [[nodiscard]] const T& value() const& { return std::get<T>(storage_); }
    [[nodiscard]] T&& value() && { return std::move(std::get<T>(storage_)); }
    [[nodiscard]] const HipError& error() const noexcept { return error_; }
private:
    std::variant<std::monostate,T> storage_{};
    HipError error_{};
};
template <> class Result<void> {
public:
    static Result make_value() { Result r; r.ok_=true; return r; }
    static Result make_error(HipError e) { Result r; r.error_=std::move(e); return r; }
    [[nodiscard]] bool has_value() const noexcept { return ok_; }
    [[nodiscard]] explicit operator bool() const noexcept { return ok_; }
    [[nodiscard]] const HipError& error() const noexcept { return error_; }
private:
    bool ok_{false};
    HipError error_{};
};

struct HipDeviceInfo {
    int device_index{-1};
    std::string name{};
    std::string gcn_arch_name{};
    std::size_t total_global_mem_bytes{0};
    bool is_gfx1150{false};
};
struct ComputeConfig {
    int preferred_device_index{0};
    bool require_gfx1150_match{false};
    bool allow_cpu_fallback{true};
    bool prefer_hip{true};
    // Optional shared ledger, only for a separately confirmed UMA system.
    // All ledger and provider access must be serialized by the owner.
    std::shared_ptr<mtb::memory::MtbUmaMemoryManager> uma_budget{};
};
struct ComputeTelemetry {
    bool initialized{false};
    bool hip_sdk_compiled{false};
    ComputeBackend active_backend{ComputeBackend::None}; // buffer allocation route
    ComputeBackend last_execution_backend{ComputeBackend::None}; // successful kernel only
    int active_device_index{-1};
    std::string active_device_name{};
    std::string active_arch_name{};
    std::size_t allocated_bytes{0};
    std::uint64_t uploads{0}, downloads{0};
    std::uint64_t gpu_operations{0}, simulated_operations{0}, cpu_fallback_operations{0};
    std::uint64_t device_failures{0}, release_failures{0};
    bool uma_budget_enabled{false};
    std::uint64_t budget_rejections{0}, budget_release_failures{0};
};

using CpuComputeKernel=std::function<bool(const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t)>;
// Device pointers valid only within the call. Enqueue work only on supplied
// stream, return zero on successful launch, nonzero on error. No host access
// to device pointers, no retaining pointers or changing devices.
using DeviceComputeKernel=std::function<int(const void*,std::size_t,void*,std::size_t,void*)>;

// Test seam: all transfer/execute calls must be complete on return, including
// failure paths. Injected adapters are always reported as SimulatedDevice.
class DeviceTransport {
public:
    virtual ~DeviceTransport()=default;
    virtual int allocate(std::size_t,void*&) noexcept=0;
    virtual int release(void*) noexcept=0;
    virtual int upload(void*,const void*,std::size_t) noexcept=0;
    virtual int download(void*,const void*,std::size_t) noexcept=0;
    virtual int execute(const DeviceComputeKernel&,const void*,std::size_t,void*,std::size_t) noexcept=0;
};

namespace detail { struct Session; }

class HipBuffer {
public:
    HipBuffer() noexcept=default;
    ~HipBuffer();
    HipBuffer(const HipBuffer&)=delete;
    HipBuffer& operator=(const HipBuffer&)=delete;
    HipBuffer(HipBuffer&&) noexcept;
    HipBuffer& operator=(HipBuffer&&) noexcept;
    [[nodiscard]] std::size_t size_bytes() const noexcept { return bytes_; }
    [[nodiscard]] bool uses_device_memory() const noexcept { return device_ptr_!=nullptr; }
private:
    friend class MtbHipComputeProvider;
    void reset() noexcept;
    std::shared_ptr<detail::Session> session_{};
    std::size_t bytes_{0};
    void* device_ptr_{nullptr};
    std::vector<std::uint8_t> host_{};
    std::uint64_t budget_id_{0}, budget_serial_{0};
};

// Serialized access only. Each buffer retains its original session, so
// destruction after provider shutdown/reinitialization is safe.
class MtbHipComputeProvider {
public:
    explicit MtbHipComputeProvider(CpuComputeKernel cpu={},DeviceComputeKernel device={});
    ~MtbHipComputeProvider();
    MtbHipComputeProvider(const MtbHipComputeProvider&)=delete;
    MtbHipComputeProvider& operator=(const MtbHipComputeProvider&)=delete;
    MtbHipComputeProvider(MtbHipComputeProvider&&) noexcept;
    MtbHipComputeProvider& operator=(MtbHipComputeProvider&&) noexcept;
    [[nodiscard]] static std::vector<HipDeviceInfo> detect_devices();
    [[nodiscard]] Result<void> initialize(const ComputeConfig&);
    [[nodiscard]] Result<void> initialize_simulated(const ComputeConfig&,std::shared_ptr<DeviceTransport>);
    void shutdown() noexcept;
    [[nodiscard]] Result<HipBuffer> allocate_buffer(std::size_t);
    [[nodiscard]] Result<void> free_buffer(HipBuffer&);
    // Blocking transfers: caller may immediately reuse the host buffer.
    [[nodiscard]] Result<void> upload(HipBuffer&,const std::uint8_t*,std::size_t);
    [[nodiscard]] Result<void> download(std::uint8_t*,const HipBuffer&,std::size_t);
    // Stages output; failure never publishes a partial result to caller.
    [[nodiscard]] Result<void> execute_or_fallback(const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t);
    [[nodiscard]] bool is_initialized() const noexcept { return static_cast<bool>(session_); }
    [[nodiscard]] ComputeTelemetry telemetry() const;
private:
    [[nodiscard]] Result<void> start(const ComputeConfig&,ComputeBackend,std::shared_ptr<DeviceTransport>,const HipDeviceInfo&);
    std::shared_ptr<detail::Session> session_{};
    ComputeConfig config_{};
    CpuComputeKernel cpu_{};
    DeviceComputeKernel device_{};
};
} // namespace mtb::hip
