#pragma once

#include "mtb_hip_compute_provider.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtb::mtbx {

// Stable POD payload for the optional HIP kernel. Indices refer to the
// immutable input array for this simulation step, not persistent body IDs.
struct BroadphaseAabb { float min[3]; float max[3]; };
struct BroadphasePair {
    std::uint32_t first, second;
    friend bool operator==(const BroadphasePair& a,const BroadphasePair& b) noexcept {
        return a.first==b.first && a.second==b.second;
    }
};
struct BroadphaseLimits {
    std::size_t max_candidates{1u<<20};
    std::size_t max_pairs{1u<<18};
};
inline constexpr std::size_t broadphase_hard_candidate_limit=1u<<22;
enum class BroadphaseError {
    None, NotInitialized, InvalidLimits, InvalidBounds, CandidateCapacity,
    PairCapacity, ComputeFailed, InvalidKernelOutput, AllocationFailed
};
struct BroadphaseRun {
    BroadphaseError error{BroadphaseError::None};
    // Successful physics publication only; None on failure/empty workload.
    hip::ComputeBackend backend{hip::ComputeBackend::None};
    bool rejected_device_output{false};
    [[nodiscard]] explicit operator bool() const noexcept { return error==BroadphaseError::None; }
};

// Computes n*(n-1)/2 without overflow. Leaves count untouched on failure.
[[nodiscard]] bool checked_broadphase_candidates(std::size_t n,std::size_t& count) noexcept;

// Serialized access, matching the owning compute provider. Native callback
// must implement the documented flag ABI; null callback never claims HIP.
class HipBroadphase {
public:
    explicit HipBroadphase(hip::DeviceComputeKernel kernel={});
    [[nodiscard]] hip::Result<void> initialize(const hip::ComputeConfig&);
    [[nodiscard]] hip::Result<void> initialize_simulated(
        const hip::ComputeConfig&,std::shared_ptr<hip::DeviceTransport>);
    void shutdown() noexcept;
    [[nodiscard]] hip::ComputeTelemetry compute_telemetry() const { return compute_.telemetry(); }
    // Deterministic lexicographic pairs, inclusive touching bounds.
    // On ANY error destination remains unchanged, including capacity overflow.
    [[nodiscard]] BroadphaseRun find_pairs(const std::vector<BroadphaseAabb>&,
        const BroadphaseLimits&,std::vector<BroadphasePair>& destination);
private:
    hip::MtbHipComputeProvider compute_;
    bool allow_cpu_fallback_{false};
};

// Defined in mtbx_hip_broadphase_native.hip (optional, not linked on CPU).
// Output is exactly one byte per ordered i<j candidate: 1 = disjoint,
// 2 = overlapping. 0 or other values are rejected. All bytes must be written.
[[nodiscard]] hip::DeviceComputeKernel make_native_broadphase_kernel();
} // namespace mtb::mtbx
