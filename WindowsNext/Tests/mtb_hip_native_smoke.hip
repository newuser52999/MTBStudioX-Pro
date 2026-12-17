// Optional HIP compiler target. Does not pass on CPU or simulated fallback.
#include "../Source/Core/mtb_hip_compute_provider.hpp"
#include <hip/hip_runtime.h>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
__global__ void invert_bytes(const std::uint8_t* in,std::uint8_t* out,std::size_t n) {
    const auto i=static_cast<std::size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
    if(i<n) out[i]=static_cast<std::uint8_t>(in[i]^0xffu);
}
}
int main() {
    constexpr std::size_t n=1024;
    mtb::hip::MtbHipComputeProvider provider({},[](const void* in,std::size_t in_n,
        void* out,std::size_t out_n,void* stream) {
        if(in_n!=n || out_n!=n) return -1;
        hipLaunchKernelGGL(invert_bytes,dim3(4),dim3(256),0,
            static_cast<hipStream_t>(stream),static_cast<const std::uint8_t*>(in),
            static_cast<std::uint8_t*>(out),in_n);
        return static_cast<int>(hipGetLastError());
    });
    mtb::hip::ComputeConfig config{};
    config.allow_cpu_fallback=false;
    config.require_gfx1150_match=true;
    const auto init=provider.initialize(config);
    if(!init) { std::cerr<<"HIP initialization failed: "<<init.error().message<<'\n'; return 1; }
    std::vector<std::uint8_t> in(n),out(n);
    for(std::size_t i=0;i<n;++i) in[i]=static_cast<std::uint8_t>(i%256u);
    const auto r=provider.execute_or_fallback(in.data(),in.size(),out.data(),out.size());
    if(!r) { std::cerr<<"HIP execution failed: "<<r.error().message<<'\n'; return 2; }
    for(std::size_t i=0;i<n;++i)
        if(out[i]!=static_cast<std::uint8_t>(in[i]^0xffu)) return 3;
    const auto t=provider.telemetry();
    if(!t.hip_sdk_compiled || t.last_execution_backend!=mtb::hip::ComputeBackend::HipDevice ||
       t.gpu_operations!=1 || t.cpu_fallback_operations!=0 || t.simulated_operations!=0 ||
       t.allocated_bytes!=0 || t.release_failures!=0) return 4;
    std::cout<<"PASS: native HIP gfx1150 byte kernel on "<<t.active_device_name
             <<" ("<<t.active_arch_name<<")\n";
    return 0;
}
