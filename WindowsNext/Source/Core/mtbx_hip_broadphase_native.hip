#include <hip/hip_runtime.h>
#include "mtbx_hip_broadphase.hpp"

namespace mtb::mtbx {
namespace {
// A work item owns one row of the triangular pair matrix. Each writes
// disjoint bytes; no atomics, wave ballots, shared counters or barriers.
// The host hard cap ensures all products below fit size_t on 32/64-bit.
__global__ void aabb_flags(const BroadphaseAabb* bounds,std::size_t n,std::uint8_t* out) {
    const auto i=static_cast<std::size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
    if(i>=n-1) return;
    auto slot=i*(2*n-i-1)/2;
    const auto a=bounds[i];
    for(auto j=i+1;j<n;++j) {
        const auto b=bounds[j];
        bool overlap=true;
        for(int k=0;k<3;++k)
            if(a.max[k]<b.min[k] || b.max[k]<a.min[k]) overlap=false;
        out[slot++]=overlap?std::uint8_t{2}:std::uint8_t{1};
    }
}
}
hip::DeviceComputeKernel make_native_broadphase_kernel() {
    return [](const void* in,std::size_t in_n,void* out,std::size_t out_n,void* stream) -> int {
        if(!in || !out || !stream || in_n%sizeof(BroadphaseAabb)!=0) return -1;
        const auto n=in_n/sizeof(BroadphaseAabb);
        std::size_t expected=0;
        if(n<2 || !checked_broadphase_candidates(n,expected) ||
           expected!=out_n || expected>broadphase_hard_candidate_limit) return -1;
        constexpr unsigned threads=128;
        const auto blocks=static_cast<unsigned>((n-1+threads-1)/threads);
        hipLaunchKernelGGL(aabb_flags,dim3(blocks),dim3(threads),0,
            static_cast<hipStream_t>(stream),static_cast<const BroadphaseAabb*>(in),
            n,static_cast<std::uint8_t*>(out));
        return static_cast<int>(hipGetLastError());
    };
}
} // namespace mtb::mtbx
