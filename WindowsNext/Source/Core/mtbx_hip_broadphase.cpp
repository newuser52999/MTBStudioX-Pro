#include "mtbx_hip_broadphase.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace mtb::mtbx {
static_assert(std::is_trivially_copyable_v<BroadphaseAabb>);
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
static_assert(sizeof(BroadphaseAabb)==6*sizeof(float));
static_assert(sizeof(BroadphasePair)==2*sizeof(std::uint32_t));

bool checked_broadphase_candidates(std::size_t n,std::size_t& count) noexcept {
    if(n<2) { count=0; return true; }
    auto a=n,b=n-1;
    if((a%2u)==0) a/=2; else b/=2;
    if(a>(std::numeric_limits<std::size_t>::max)()/b) return false;
    count=a*b;
    return true;
}
namespace {
bool valid(const BroadphaseAabb& a) noexcept {
    for(std::size_t k=0;k<3;++k)
        if(!std::isfinite(a.min[k]) || !std::isfinite(a.max[k]) || a.min[k]>a.max[k]) return false;
    return true;
}
bool overlaps(const BroadphaseAabb& a,const BroadphaseAabb& b) noexcept {
    for(std::size_t k=0;k<3;++k)
        if(a.max[k]<b.min[k] || b.max[k]<a.min[k]) return false;
    return true;
}
bool cpu_flags(const std::uint8_t* in,std::size_t in_n,std::uint8_t* out,std::size_t out_n) noexcept {
    if(!in || !out || in_n%sizeof(BroadphaseAabb)!=0) return false;
    const auto n=in_n/sizeof(BroadphaseAabb);
    std::size_t count=0;
    if(!checked_broadphase_candidates(n,count) || count!=out_n ||
       count>broadphase_hard_candidate_limit) return false;
    std::size_t slot=0;
    for(std::size_t i=0;i<n;++i) {
        BroadphaseAabb a{};
        std::memcpy(&a,in+i*sizeof(a),sizeof(a));
        for(std::size_t j=i+1;j<n;++j) {
            BroadphaseAabb b{};
            std::memcpy(&b,in+j*sizeof(b),sizeof(b));
            out[slot++]=overlaps(a,b)?std::uint8_t{2}:std::uint8_t{1};
        }
    }
    return slot==count;
}
bool valid_flags(const std::vector<std::uint8_t>& flags) noexcept {
    return std::all_of(flags.begin(),flags.end(),[](auto f){return f==1 || f==2;});
}
}
HipBroadphase::HipBroadphase(hip::DeviceComputeKernel kernel)
    :compute_(cpu_flags,std::move(kernel)) {}
hip::Result<void> HipBroadphase::initialize(const hip::ComputeConfig& cfg) {
    auto r=compute_.initialize(cfg);
    if(r) allow_cpu_fallback_=cfg.allow_cpu_fallback;
    return r;
}
hip::Result<void> HipBroadphase::initialize_simulated(const hip::ComputeConfig& cfg,
        std::shared_ptr<hip::DeviceTransport> transport) {
    auto r=compute_.initialize_simulated(cfg,std::move(transport));
    if(r) allow_cpu_fallback_=cfg.allow_cpu_fallback;
    return r;
}
void HipBroadphase::shutdown() noexcept {
    compute_.shutdown();
    allow_cpu_fallback_=false;
}
BroadphaseRun HipBroadphase::find_pairs(const std::vector<BroadphaseAabb>& bounds,
        const BroadphaseLimits& limits,std::vector<BroadphasePair>& destination) {
    if(!compute_.is_initialized()) return {BroadphaseError::NotInitialized};
    if(limits.max_candidates>broadphase_hard_candidate_limit ||
       limits.max_pairs>limits.max_candidates) return {BroadphaseError::InvalidLimits};
    const auto n=bounds.size();
    std::size_t count=0;
    if(n>(std::numeric_limits<std::uint32_t>::max)() ||
       n>(std::numeric_limits<std::size_t>::max)()/sizeof(BroadphaseAabb) ||
       !checked_broadphase_candidates(n,count) || count>limits.max_candidates)
        return {BroadphaseError::CandidateCapacity};
    if(!std::all_of(bounds.begin(),bounds.end(),valid)) return {BroadphaseError::InvalidBounds};
    if(count==0) { destination.clear(); return {}; }
    bool rejected=false;
    try {
        std::vector<std::uint8_t> flags(count);
        const auto* input=reinterpret_cast<const std::uint8_t*>(bounds.data());
        const auto in_n=n*sizeof(BroadphaseAabb);
        const auto result=compute_.execute_or_fallback(input,in_n,flags.data(),flags.size());
        if(!result) return {BroadphaseError::ComputeFailed};
        auto backend=compute_.telemetry().last_execution_backend;
        if(!valid_flags(flags)) {
            rejected=true;
            if(!allow_cpu_fallback_ || !cpu_flags(input,in_n,flags.data(),flags.size()))
                return {BroadphaseError::InvalidKernelOutput,hip::ComputeBackend::None,true};
            backend=hip::ComputeBackend::CpuFallback;
        }
        const auto total=static_cast<std::size_t>(std::count(flags.begin(),flags.end(),std::uint8_t{2}));
        if(total>limits.max_pairs)
            return {BroadphaseError::PairCapacity,hip::ComputeBackend::None,rejected};
        std::vector<BroadphasePair> candidate;
        candidate.reserve(total);
        std::size_t slot=0;
        for(std::size_t i=0;i<n;++i)
            for(std::size_t j=i+1;j<n;++j)
                if(flags[slot++]==2)
                    candidate.push_back({static_cast<std::uint32_t>(i),static_cast<std::uint32_t>(j)});
        destination.swap(candidate);
        return {BroadphaseError::None,backend,rejected};
    } catch(const std::bad_alloc&) {
        return {BroadphaseError::AllocationFailed,hip::ComputeBackend::None,rejected};
    } catch(const std::length_error&) {
        return {BroadphaseError::AllocationFailed,hip::ComputeBackend::None,rejected};
    }
}
} // namespace mtb::mtbx
