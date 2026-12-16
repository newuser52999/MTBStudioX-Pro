// Native-only test: refuses CPU or simulated device success.
#include "../Source/Core/mtbx_hip_broadphase.hpp"
#include <iostream>
int main() {
    using namespace mtb::mtbx;
    using namespace mtb::hip;
    HipBroadphase gpu(make_native_broadphase_kernel()),cpu;
    ComputeConfig device{}; device.allow_cpu_fallback=false;
    ComputeConfig host{}; host.prefer_hip=false;
    if(!gpu.initialize(device) || !cpu.initialize(host)) return 1;
    for(std::size_t n:{31u,32u,33u,63u,64u,65u,127u,128u,129u,257u}) {
        std::vector<BroadphaseAabb> a;
        for(std::size_t i=0;i<n;++i) {
            const auto x=static_cast<float>(i%17);
            const auto y=static_cast<float>((i/17)%3);
            a.push_back({{x,y,0},{x+1,y+1,1}});
        }
        std::vector<BroadphasePair> g,c;
        const auto gr=gpu.find_pairs(a,{},g);
        const auto cr=cpu.find_pairs(a,{},c);
        if(!gr || !cr || gr.backend!=ComputeBackend::HipDevice ||
           cr.backend!=ComputeBackend::CpuFallback || g!=c || g.empty()) return 2;
    }
    const auto t=gpu.compute_telemetry();
    if(!t.hip_sdk_compiled || t.gpu_operations!=10 || t.cpu_fallback_operations ||
       t.simulated_operations || t.allocated_bytes || t.release_failures) return 3;
    std::cout<<"Native HIP broadphase parity passed on "<<t.active_arch_name<<'\n';
    return 0;
}
