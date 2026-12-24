#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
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
#include <windows.h>
#endif

namespace mtb::memory {

inline constexpr std::uint64_t kBytesPerMiB = 1024ULL * 1024ULL;
inline constexpr std::uint64_t kBytesPerGiB = 1024ULL * 1024ULL * 1024ULL;
inline constexpr std::uint64_t kDefaultHx470PhysicalBytes = 32ULL * kBytesPerGiB;
inline constexpr std::uint64_t kDefaultOsReservedBytes = 6ULL * kBytesPerGiB;

enum class UmaDomain : std::uint8_t { CpuHost, GpuRender, NpuWeights, MediaCodec };
enum class EvictionPriority : std::uint8_t { CriticalPinned, High, Normal, LowCache };
enum class PressureLevel : std::uint8_t { Normal, Elevated, Critical };
enum class UmaErrorCode : std::uint32_t {
    None, InvalidArgument, InvalidState, DuplicateAllocationId,
    AllocationNotFound, ArithmeticOverflow, BudgetExceeded, StaleAllocation
};
struct UmaError { UmaErrorCode code{UmaErrorCode::None}; std::string message{}; };

template <typename T>
class Result {
public:
    static Result make_value(T val) {
        Result r;
        r.storage_.template emplace<T>(std::move(val));
        return r;
    }
    static Result make_error(UmaError err) {
        Result r;
        r.error_ = std::move(err);
        return r;
    }
    [[nodiscard]] bool has_value() const noexcept { return std::holds_alternative<T>(storage_); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] T& value() & { return std::get<T>(storage_); }
    [[nodiscard]] const T& value() const& { return std::get<T>(storage_); }
    [[nodiscard]] T&& value() && { return std::move(std::get<T>(storage_)); }
    [[nodiscard]] const UmaError& error() const& noexcept { return error_; }
private:
    std::variant<std::monostate,T> storage_{};
    UmaError error_{};
};

template <>
class Result<void> {
public:
    static Result make_value(std::monostate) { Result r; r.ok_=true; return r; }
    static Result make_error(UmaError err) { Result r; r.error_=std::move(err); return r; }
    [[nodiscard]] bool has_value() const noexcept { return ok_; }
    [[nodiscard]] explicit operator bool() const noexcept { return ok_; }
    [[nodiscard]] const UmaError& error() const& noexcept { return error_; }
private:
    bool ok_{false};
    UmaError error_{};
};

[[nodiscard]] constexpr std::optional<std::uint64_t> checked_add_u64(
    std::uint64_t a, std::uint64_t b) noexcept {
    if (a > (std::numeric_limits<std::uint64_t>::max)() - b) return std::nullopt;
    return a+b;
}
[[nodiscard]] constexpr std::uint64_t saturating_sub_u64(
    std::uint64_t a, std::uint64_t b) noexcept { return a>=b ? a-b : 0u; }
[[nodiscard]] constexpr std::uint64_t saturating_add_u64(
    std::uint64_t a, std::uint64_t b) noexcept {
    const auto value=checked_add_u64(a,b);
    return value ? *value : (std::numeric_limits<std::uint64_t>::max)();
}

// Default values form an explicitly estimated reference profile, not detected hardware.
struct UmaPlatformSnapshot {
    std::uint64_t physical_ram_bytes{kDefaultHx470PhysicalBytes};
    std::uint64_t os_available_ram_bytes{26ULL*kBytesPerGiB};
    std::uint64_t os_reserved_floor_bytes{kDefaultOsReservedBytes};
    bool is_unified_memory{true};
    bool physical_estimated{true};
    bool os_available_known{false};
    // Only resident bytes owned by this application, measured in the same
    // snapshot and already included in OS used memory, may be added back.
    std::uint64_t tracked_app_resident_bytes{0};
    // Total process GPU allowance, NOT additional free memory; zero is real.
    std::optional<std::uint64_t> live_gpu_budget_bytes{};
    // Explicit policy estimate when no device budget has been queried.
    std::uint64_t estimated_gpu_cap_bytes{16ULL*kBytesPerGiB};
    std::uint64_t gpu_dedicated_carveout_bytes{0}; // informational, never additive
};
struct EffectiveUmaBudget {
    bool valid{false};
    bool physical_estimated{true};
    bool live_gpu_budget{false};
    bool os_available_known{false};
    std::uint64_t physical_total_bytes{0};
    std::uint64_t reserved_system_bytes{0};
    std::uint64_t effective_app_budget_bytes{0};
    std::uint64_t effective_gpu_cap_bytes{0};
};

[[nodiscard]] inline EffectiveUmaBudget compute_effective_uma_pool(
    const UmaPlatformSnapshot& s) noexcept {
    EffectiveUmaBudget b{};
    if (!s.is_unified_memory || !s.physical_ram_bytes) return b;
    if (s.os_available_known) {
        if (s.os_available_ram_bytes > s.physical_ram_bytes) return b;
        if (s.tracked_app_resident_bytes > s.physical_ram_bytes-s.os_available_ram_bytes) return b;
    } else if (s.tracked_app_resident_bytes != 0) return b;

    b.valid=true;
    b.physical_estimated=s.physical_estimated;
    b.os_available_known=s.os_available_known;
    b.live_gpu_budget=s.live_gpu_budget_bytes.has_value();
    b.physical_total_bytes=s.physical_ram_bytes;
    const auto other_used=s.os_available_known
        ? s.physical_ram_bytes-s.os_available_ram_bytes-s.tracked_app_resident_bytes : 0u;
    b.reserved_system_bytes=(std::min)(s.physical_ram_bytes,
        (std::max)(s.os_reserved_floor_bytes,other_used));
    b.effective_app_budget_bytes=s.physical_ram_bytes-b.reserved_system_bytes;
    b.effective_gpu_cap_bytes=(std::min)(b.effective_app_budget_bytes,
        s.live_gpu_budget_bytes.value_or(s.estimated_gpu_cap_bytes));
    return b;
}

// Host-only probe: caller must independently verify the adapter is UMA.
// No DXGI result is invented. On failure, fallback RAM remains an estimate,
// and GPU allowance is zero until the caller supplies a budget or estimate.
[[nodiscard]] inline UmaPlatformSnapshot query_host_uma_snapshot(
    std::uint64_t fallback_physical_bytes=kDefaultHx470PhysicalBytes,
    std::uint64_t reserved_floor_bytes=kDefaultOsReservedBytes,
    bool adapter_confirmed_uma=false) noexcept {
    UmaPlatformSnapshot s{};
    s.is_unified_memory=adapter_confirmed_uma;
    s.physical_ram_bytes=fallback_physical_bytes;
    s.os_available_ram_bytes=0;
    s.os_reserved_floor_bytes=reserved_floor_bytes;
    s.estimated_gpu_cap_bytes=0;
#if defined(_WIN32)
    MEMORYSTATUSEX mem{};
    mem.dwLength=sizeof(mem);
    if (::GlobalMemoryStatusEx(&mem)!=FALSE) {
        s.physical_ram_bytes=static_cast<std::uint64_t>(mem.ullTotalPhys);
        s.os_available_ram_bytes=static_cast<std::uint64_t>(mem.ullAvailPhys);
        s.os_available_known=true;
        s.physical_estimated=false;
    }
#endif
    return s;
}

struct UmaAllocationRecord {
    std::uint64_t allocation_id{0};
    std::string tag{};
    UmaDomain domain{UmaDomain::CpuHost};
    EvictionPriority priority{EvictionPriority::Normal};
    std::uint64_t size_bytes{0};
    std::uint64_t last_access_tick{0};
    std::uint64_t serial{0}; // distinct lifetime even if the client reuses an ID
};
struct UmaAllocationIdentity { std::uint64_t id{0}, serial{0}; };
struct EvictionPlan {
    std::vector<UmaAllocationRecord> victims{};
    std::uint64_t planned_total_bytes{0};
    std::uint64_t planned_gpu_bytes{0};
};
struct UmaManagerConfig {
    UmaPlatformSnapshot platform{};
    double enter_elevated_ratio{0.75};
    double exit_elevated_ratio{0.65};
    double enter_critical_ratio{0.88};
    double exit_critical_ratio{0.78};
    float min_resolution_scale{0.50f};
    float max_resolution_scale{1.00f};
};
struct UmaTelemetry {
    std::uint64_t total_allocated_bytes{0},cpu_allocated_bytes{0},gpu_allocated_bytes{0},
        npu_allocated_bytes{0},media_allocated_bytes{0},peak_allocated_bytes{0};
    double total_pressure_ratio{0.0},gpu_pressure_ratio{0.0},pressure_ratio{0.0};
    PressureLevel pressure_level{PressureLevel::Normal};
    float recommended_resolution_scale{1.0f};
    std::uint64_t active_allocations{0},eviction_count{0},evicted_bytes_total{0};
};

class MtbUmaMemoryManager {
public:
    MtbUmaMemoryManager() = default;
    MtbUmaMemoryManager(const MtbUmaMemoryManager&) = delete;
    MtbUmaMemoryManager& operator=(const MtbUmaMemoryManager&) = delete;
    MtbUmaMemoryManager(MtbUmaMemoryManager&&) = delete;
    MtbUmaMemoryManager& operator=(MtbUmaMemoryManager&&) = delete;
    [[nodiscard]] Result<void> initialize(const UmaManagerConfig& config) {
        const std::lock_guard<std::mutex> lock(mutex_);
        const auto next=compute_effective_uma_pool(config.platform);
        if (!next.valid || !valid_settings(config))
            return fail<void>(UmaErrorCode::InvalidArgument,"Invalid UMA snapshot or settings.");
        if (!allocations_.empty())
            return fail<void>(UmaErrorCode::InvalidState,"Release live allocations before reinitializing.");
        config_=config; budget_=next; telemetry_={}; initialized_=true;
        recompute();
        return ok();
    }
    [[nodiscard]] Result<void> update_platform_snapshot(const UmaPlatformSnapshot& s) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<void>(UmaErrorCode::InvalidState,"Manager not initialized.");
        const auto next=compute_effective_uma_pool(s);
        if (!next.valid) return fail<void>(UmaErrorCode::InvalidArgument,"Invalid UMA snapshot.");
        config_.platform=s; budget_=next; recompute();
        return ok();
    }

    // Admission is side-effect-free on failure. The owner should preflight
    // before actual allocation, release proposed victims, then retry admission.
    // Recording is not a GPU allocator and never releases physical resources.
    [[nodiscard]] Result<void> track_allocation(
        std::uint64_t id,std::string tag,UmaDomain domain,EvictionPriority priority,
        std::uint64_t bytes,std::uint64_t tick=0) {
        const std::lock_guard<std::mutex> lock(mutex_);
        return track_locked(id,std::move(tag),domain,priority,bytes,tick);
    }

    // Allocate the ID and return its lifetime serial in the same transaction.
    // No caller-side scan, reservation race, or post-admission serial lookup.
    [[nodiscard]] Result<UmaAllocationIdentity> reserve_allocation(
        std::string tag,UmaDomain domain,EvictionPriority priority,
        std::uint64_t bytes,std::uint64_t tick=0) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<UmaAllocationIdentity>(UmaErrorCode::InvalidState,"Manager not initialized.");
        std::uint64_t highest=0;
        for (const auto& a:allocations_) highest=(std::max)(highest,a.allocation_id);
        if (highest==(std::numeric_limits<std::uint64_t>::max)())
            return fail<UmaAllocationIdentity>(UmaErrorCode::ArithmeticOverflow,"Allocation ID space exhausted.");
        const auto id=highest+1;
        const auto serial=next_serial_;
        auto tracked=track_locked(id,std::move(tag),domain,priority,bytes,tick);
        if (!tracked) return Result<UmaAllocationIdentity>::make_error(tracked.error());
        return Result<UmaAllocationIdentity>::make_value({id,serial});
    }

private:
    // Caller holds mutex_. No externally callable operations while locked.
    [[nodiscard]] Result<void> track_locked(
        std::uint64_t id,std::string tag,UmaDomain domain,EvictionPriority priority,
        std::uint64_t bytes,std::uint64_t tick) {
        if (!initialized_) return fail<void>(UmaErrorCode::InvalidState,"Manager not initialized.");
        if (!id || !bytes || !valid_domain(domain) || !valid_priority(priority))
            return fail<void>(UmaErrorCode::InvalidArgument,"Invalid allocation.");
        if (find(id)!=allocations_.end())
            return fail<void>(UmaErrorCode::DuplicateAllocationId,"Duplicate allocation ID.");
        const auto total=checked_add_u64(telemetry_.total_allocated_bytes,bytes);
        const auto gpu=checked_add_u64(telemetry_.gpu_allocated_bytes,domain==UmaDomain::GpuRender?bytes:0u);
        if (!total || !gpu || next_serial_==(std::numeric_limits<std::uint64_t>::max)())
            return fail<void>(UmaErrorCode::ArithmeticOverflow,"Allocation counter overflow.");
        if (*total>budget_.effective_app_budget_bytes ||
            (domain==UmaDomain::GpuRender && *gpu>budget_.effective_gpu_cap_bytes))
            return fail<void>(UmaErrorCode::BudgetExceeded,"Insufficient allowance; plan eviction or refuse.");
        allocations_.push_back({id,std::move(tag),domain,priority,bytes,tick,next_serial_});
        ++next_serial_;
        domain_bytes(domain)+=bytes; telemetry_.total_allocated_bytes=*total;
        telemetry_.active_allocations=static_cast<std::uint64_t>(allocations_.size());
        telemetry_.peak_allocated_bytes=(std::max)(telemetry_.peak_allocated_bytes,*total);
        recompute(); return ok();
    }

public:
    // Preflight both GPU and overall constraints. Does not change any records.
    // Incoming lower-priority resources cannot displace higher-priority ones.
    [[nodiscard]] Result<EvictionPlan> plan_eviction_for_allocation(
        UmaDomain domain,EvictionPriority priority,std::uint64_t bytes) const {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<EvictionPlan>(UmaErrorCode::InvalidState,"Manager not initialized.");
        if (!valid_domain(domain) || !valid_priority(priority) || !bytes)
            return fail<EvictionPlan>(UmaErrorCode::InvalidArgument,"Invalid allocation request.");
        const auto total=checked_add_u64(telemetry_.total_allocated_bytes,bytes);
        const auto gpu=checked_add_u64(telemetry_.gpu_allocated_bytes,domain==UmaDomain::GpuRender?bytes:0u);
        if (!total || !gpu) return fail<EvictionPlan>(UmaErrorCode::ArithmeticOverflow,"Request overflow.");
        if (bytes>budget_.effective_app_budget_bytes ||
            (domain==UmaDomain::GpuRender && bytes>budget_.effective_gpu_cap_bytes))
            return fail<EvictionPlan>(UmaErrorCode::BudgetExceeded,"Request alone exceeds budget.");
        const auto needed_total=saturating_sub_u64(*total,budget_.effective_app_budget_bytes);
        const auto needed_gpu=domain==UmaDomain::GpuRender
            ? saturating_sub_u64(*gpu,budget_.effective_gpu_cap_bytes):0u;
        return make_plan(needed_total,needed_gpu,priority,std::nullopt);
    }
    [[nodiscard]] Result<EvictionPlan> plan_eviction_up_to(
        std::uint64_t target,std::optional<UmaDomain> domain=std::nullopt) const {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<EvictionPlan>(UmaErrorCode::InvalidState,"Manager not initialized.");
        if (domain && !valid_domain(*domain))
            return fail<EvictionPlan>(UmaErrorCode::InvalidArgument,"Invalid domain.");
        return make_plan(target,0,EvictionPriority::CriticalPinned,domain);
    }
    // Only call after the owner has actually released the physical resource
    // and completed required synchronization. Serial rejects stale plans.
    [[nodiscard]] Result<void> confirm_eviction(std::uint64_t id,std::uint64_t serial) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<void>(UmaErrorCode::InvalidState,"Manager not initialized.");
        const auto i=find(id);
        if (i==allocations_.end()) return fail<void>(UmaErrorCode::AllocationNotFound,"Allocation not found.");
        if (i->serial!=serial) return fail<void>(UmaErrorCode::StaleAllocation,"Allocation lifetime changed.");
        if (i->priority==EvictionPriority::CriticalPinned)
            return fail<void>(UmaErrorCode::InvalidArgument,"Pinned allocation cannot be evicted.");
        telemetry_.eviction_count=saturating_add_u64(telemetry_.eviction_count,1);
        telemetry_.evicted_bytes_total=saturating_add_u64(telemetry_.evicted_bytes_total,i->size_bytes);
        erase(i); return ok();
    }
    // Explicit owner-confirmed normal release, including pinned resources.
    [[nodiscard]] Result<void> release_allocation(std::uint64_t id,std::uint64_t serial) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<void>(UmaErrorCode::InvalidState,"Manager not initialized.");
        const auto i=find(id);
        if (i==allocations_.end()) return fail<void>(UmaErrorCode::AllocationNotFound,"Allocation not found.");
        if (i->serial!=serial) return fail<void>(UmaErrorCode::StaleAllocation,"Allocation lifetime changed.");
        erase(i); return ok();
    }
    [[nodiscard]] Result<void> touch_allocation(std::uint64_t id,std::uint64_t tick) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return fail<void>(UmaErrorCode::InvalidState,"Manager not initialized.");
        const auto i=find(id);
        if (i==allocations_.end()) return fail<void>(UmaErrorCode::AllocationNotFound,"Allocation not found.");
        i->last_access_tick=tick; return ok();
    }
    [[nodiscard]] std::optional<std::uint64_t> allocation_serial(std::uint64_t id) const {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& a:allocations_) if (a.allocation_id==id) return a.serial;
        return std::nullopt;
    }
    [[nodiscard]] bool is_initialized() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return initialized_;
    }
    [[nodiscard]] std::uint64_t available_budget_bytes() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return saturating_sub_u64(budget_.effective_app_budget_bytes,telemetry_.total_allocated_bytes);
    }
    // Value snapshots prevent aliases into mutable state escaping the lock.
    [[nodiscard]] EffectiveUmaBudget budget() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return budget_;
    }
    [[nodiscard]] UmaTelemetry telemetry() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return telemetry_;
    }
    [[nodiscard]] std::vector<UmaAllocationRecord> allocations() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return allocations_;
    }

private:
    using Iter=std::vector<UmaAllocationRecord>::iterator;
    static Result<void> ok() { return Result<void>::make_value(std::monostate{}); }
    template <typename T> static Result<T> fail(UmaErrorCode code,std::string msg) {
        return Result<T>::make_error({code,std::move(msg)});
    }
    static bool valid_domain(UmaDomain d) noexcept {
        return static_cast<unsigned>(d)<=static_cast<unsigned>(UmaDomain::MediaCodec);
    }
    static bool valid_priority(EvictionPriority p) noexcept {
        return static_cast<unsigned>(p)<=static_cast<unsigned>(EvictionPriority::LowCache);
    }
    static bool valid_settings(const UmaManagerConfig& c) noexcept {
        return std::isfinite(c.enter_elevated_ratio) && std::isfinite(c.exit_elevated_ratio) &&
            std::isfinite(c.enter_critical_ratio) && std::isfinite(c.exit_critical_ratio) &&
            c.exit_elevated_ratio>0 && c.exit_elevated_ratio<c.enter_elevated_ratio &&
            c.enter_elevated_ratio<=c.exit_critical_ratio &&
            c.exit_critical_ratio<c.enter_critical_ratio && c.enter_critical_ratio<=1 &&
            std::isfinite(c.min_resolution_scale) && std::isfinite(c.max_resolution_scale) &&
            c.min_resolution_scale>0 && c.min_resolution_scale<=c.max_resolution_scale &&
            c.max_resolution_scale<=1;
    }
    Iter find(std::uint64_t id) {
        return std::find_if(allocations_.begin(),allocations_.end(),[id](const auto& a){return a.allocation_id==id;});
    }
    std::uint64_t& domain_bytes(UmaDomain d) noexcept {
        switch(d) {
            case UmaDomain::GpuRender: return telemetry_.gpu_allocated_bytes;
            case UmaDomain::NpuWeights: return telemetry_.npu_allocated_bytes;
            case UmaDomain::MediaCodec: return telemetry_.media_allocated_bytes;
            case UmaDomain::CpuHost: default: return telemetry_.cpu_allocated_bytes;
        }
    }
    void erase(Iter i) noexcept {
        domain_bytes(i->domain)-=i->size_bytes; telemetry_.total_allocated_bytes-=i->size_bytes;
        allocations_.erase(i);
        telemetry_.active_allocations=static_cast<std::uint64_t>(allocations_.size());
        recompute();
    }
    [[nodiscard]] Result<EvictionPlan> make_plan(
        std::uint64_t total,std::uint64_t gpu,EvictionPriority min_priority,
        std::optional<UmaDomain> domain) const {
        EvictionPlan out{};
        if (!total && !gpu) return Result<EvictionPlan>::make_value(std::move(out));
        std::vector<UmaAllocationRecord> candidates;
        for (const auto& a:allocations_) {
            if (a.priority!=EvictionPriority::CriticalPinned &&
                static_cast<unsigned>(a.priority)>=static_cast<unsigned>(min_priority) &&
                (!domain || a.domain==*domain)) candidates.push_back(a);
        }
        std::sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){
            if (a.priority!=b.priority) return static_cast<unsigned>(a.priority)>static_cast<unsigned>(b.priority);
            if (a.last_access_tick!=b.last_access_tick) return a.last_access_tick<b.last_access_tick;
            return a.serial<b.serial;
        });
        std::vector<bool> picked(candidates.size(),false);
        const auto add=[&](std::size_t i){
            picked[i]=true;
            const auto& a=candidates[i];
            out.planned_total_bytes+=a.size_bytes;
            if (a.domain==UmaDomain::GpuRender) out.planned_gpu_bytes+=a.size_bytes;
            out.victims.push_back(a);
        };
        for (std::size_t i=0;i<candidates.size() && out.planned_gpu_bytes<gpu;++i)
            if(candidates[i].domain==UmaDomain::GpuRender) add(i);
        for (std::size_t i=0;i<candidates.size() && out.planned_total_bytes<total;++i)
            if(!picked[i]) add(i);
        if (out.planned_total_bytes<total || out.planned_gpu_bytes<gpu)
            return fail<EvictionPlan>(UmaErrorCode::BudgetExceeded,"Insufficient eligible resources.");
        return Result<EvictionPlan>::make_value(std::move(out));
    }
    static double ratio(std::uint64_t used,std::uint64_t cap,bool zero_pressure) noexcept {
        if (!cap) return used || zero_pressure ? 1.0 : 0.0;
        return static_cast<double>(used)/static_cast<double>(cap);
    }
    void recompute() noexcept {
        telemetry_.total_pressure_ratio=ratio(telemetry_.total_allocated_bytes,budget_.effective_app_budget_bytes,true);
        telemetry_.gpu_pressure_ratio=ratio(telemetry_.gpu_allocated_bytes,budget_.effective_gpu_cap_bytes,false);
        const double r=(std::max)(telemetry_.total_pressure_ratio,telemetry_.gpu_pressure_ratio);
        telemetry_.pressure_ratio=r;
        switch(telemetry_.pressure_level) {
            case PressureLevel::Normal:
                if(r>=config_.enter_critical_ratio) telemetry_.pressure_level=PressureLevel::Critical;
                else if(r>=config_.enter_elevated_ratio) telemetry_.pressure_level=PressureLevel::Elevated;
                break;
            case PressureLevel::Elevated:
                if(r>=config_.enter_critical_ratio) telemetry_.pressure_level=PressureLevel::Critical;
                else if(r<config_.exit_elevated_ratio) telemetry_.pressure_level=PressureLevel::Normal;
                break;
            case PressureLevel::Critical:
                if(r<config_.exit_elevated_ratio) telemetry_.pressure_level=PressureLevel::Normal;
                else if(r<config_.exit_critical_ratio) telemetry_.pressure_level=PressureLevel::Elevated;
                break;
        }
        if(telemetry_.pressure_level==PressureLevel::Normal) telemetry_.recommended_resolution_scale=config_.max_resolution_scale;
        else if(telemetry_.pressure_level==PressureLevel::Critical) telemetry_.recommended_resolution_scale=config_.min_resolution_scale;
        else {
            const double t=std::clamp((r-config_.exit_elevated_ratio)/(config_.enter_critical_ratio-config_.exit_elevated_ratio),0.0,1.0);
            telemetry_.recommended_resolution_scale=std::clamp(
                config_.max_resolution_scale-static_cast<float>(t)*(config_.max_resolution_scale-config_.min_resolution_scale),
                config_.min_resolution_scale,config_.max_resolution_scale);
        }
    }
    mutable std::mutex mutex_{};
    bool initialized_{false};
    std::uint64_t next_serial_{1};
    UmaManagerConfig config_{};
    EffectiveUmaBudget budget_{};
    UmaTelemetry telemetry_{};
    std::vector<UmaAllocationRecord> allocations_{};
};

} // namespace mtb::memory
