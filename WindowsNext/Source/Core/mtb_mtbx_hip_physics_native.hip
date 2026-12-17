// Compile with a compatible HIP compiler, link the #72 native HIP provider.
#include "mtb_mtbx_hip_physics.hpp"
#include "mtb_hip_compute_provider.hpp"
#include <hip/hip_runtime.h>

#include <algorithm>
#include <cstring>
#include <type_traits>

namespace mtb::physics::hip_adapter {
namespace {
static_assert(std::is_trivially_copyable_v<ParticleState>);
static_assert(std::is_trivially_copyable_v<Aabb3f>);
static_assert(std::is_trivially_copyable_v<BroadPhasePair>);
static_assert(std::is_same_v<std::uint32_t,unsigned int>);
static_assert(sizeof(BroadPhasePair)==2*sizeof(std::uint32_t));
static_assert(alignof(BroadPhasePair)<=alignof(std::uint32_t));

// Grid-stride indexing, no warp masks, lane-dependent assumptions or shuffles.
// 256 threads is divisible by both hardware wave sizes; actual occupancy
// depends on hardware, kernel and launch size.
__global__ void integrate_kernel(const ParticleState* in,ParticleState* out,std::uint32_t n,IntegrationParams p) {
    const auto stride=static_cast<std::uint64_t>(blockDim.x)*gridDim.x;
    for(auto i=static_cast<std::uint64_t>(blockIdx.x)*blockDim.x+threadIdx.x;i<n;i+=stride) {
        auto v=in[i];
        if(v.inverse_mass>0) {
            v.velocity.x=(v.velocity.x+p.gravity.x*p.dt_sec)*p.linear_damping;
            v.velocity.y=(v.velocity.y+p.gravity.y*p.dt_sec)*p.linear_damping;
            v.velocity.z=(v.velocity.z+p.gravity.z*p.dt_sec)*p.linear_damping;
            v.position.x+=v.velocity.x*p.dt_sec;
            v.position.y+=v.velocity.y*p.dt_sec;
            v.position.z+=v.velocity.z*p.dt_sec;
        }
        out[i]=v;
    }
}
__global__ void pairs_kernel(const Aabb3f* boxes,std::uint32_t n,std::uint32_t cap,
                             std::uint32_t* count,BroadPhasePair* out) {
    const auto stride=static_cast<std::uint64_t>(blockDim.x)*gridDim.x;
    for(auto i=static_cast<std::uint64_t>(blockIdx.x)*blockDim.x+threadIdx.x;i<n;i+=stride) {
        const auto a=boxes[i];
        for(auto j=i+1;j<n;++j) {
            const auto b=boxes[j];
            if(a.min_pt.x<=b.max_pt.x && a.max_pt.x>=b.min_pt.x &&
               a.min_pt.y<=b.max_pt.y && a.max_pt.y>=b.min_pt.y &&
               a.min_pt.z<=b.max_pt.z && a.max_pt.z>=b.min_pt.z) {
                const auto slot=atomicAdd(count,1u); // bounded host candidate count <= 32 Mi
                if(slot<cap) out[slot]={static_cast<std::uint32_t>(i),static_cast<std::uint32_t>(j)};
            }
        }
    }
}
unsigned blocks_for(std::uint32_t count) noexcept {
    return (std::min)(65535u,(count-1u)/kRecommendedBlockThreads+1u);
}
template<class T> Result<T> translate(const mtb::hip::HipError& e) {
    return Result<T>::make_error({PhysicsErrorCode::DeviceFailure,e.message,e.native_code});
}
class NativeExecutor final : public PhysicsDeviceExecutor {
public:
    NativeExecutor():provider_({},[this](const void* in,std::size_t in_n,void* out,std::size_t out_n,void* stream) {
        const auto hip_stream=static_cast<hipStream_t>(stream);
        if(!count_) return -1;
        if(integration_) {
            if(in_n!=static_cast<std::size_t>(count_)*sizeof(ParticleState) || out_n!=in_n) return -1;
            hipLaunchKernelGGL(integrate_kernel,dim3(blocks_for(count_)),dim3(kRecommendedBlockThreads),0,hip_stream,
                static_cast<const ParticleState*>(in),static_cast<ParticleState*>(out),count_,params_);
        } else {
            if(in_n!=static_cast<std::size_t>(count_)*sizeof(Aabb3f) ||
               out_n!=sizeof(std::uint32_t)+static_cast<std::size_t>(cap_)*sizeof(BroadPhasePair)) return -1;
            auto* bytes=static_cast<std::uint8_t*>(out);
            // Byte layout: uint32 count, then capped pairs; provider zeroes output.
            hipLaunchKernelGGL(pairs_kernel,dim3(blocks_for(count_)),dim3(kRecommendedBlockThreads),0,hip_stream,
                static_cast<const Aabb3f*>(in),count_,cap_,reinterpret_cast<std::uint32_t*>(bytes),
                reinterpret_cast<BroadPhasePair*>(bytes+sizeof(std::uint32_t)));
        }
        return static_cast<int>(hipGetLastError());
    }) {}
    Result<void> open(const AdapterConfig& config,PhysicsAdapterTelemetry& t) {
        mtb::hip::ComputeConfig c{};
        c.preferred_device_index=config.preferred_device_index;
        c.require_gfx1150_match=config.require_gfx1150;
        c.allow_cpu_fallback=false;
        const auto r=provider_.initialize(c);
        if(!r) return translate<void>(r.error());
        const auto info=provider_.telemetry();
        hipDeviceProp_t props{};
        const auto e=hipGetDeviceProperties(&props,info.active_device_index);
        if(e!=hipSuccess) return Result<void>::make_error({PhysicsErrorCode::HipUnavailable,"Device properties unavailable.",static_cast<int>(e)});
        if(props.warpSize!=32 && props.warpSize!=64)
            return Result<void>::make_error({PhysicsErrorCode::HipUnavailable,"Unsupported reported wave size.",0});
        if(props.maxThreadsPerBlock<static_cast<int>(kRecommendedBlockThreads))
            return Result<void>::make_error({PhysicsErrorCode::HipUnavailable,"Device block capacity too small.",0});
        const auto architecture=info.active_arch_name.substr(0,info.active_arch_name.find(':'));
        t.active_path=architecture=="gfx1150"?PhysicsExecutionPath::HipGfx1150:PhysicsExecutionPath::HipGenericAmd;
        t.device_index=info.active_device_index; t.device_name=info.active_device_name;
        t.gcn_arch_name=info.active_arch_name; t.wavefront=evaluate_wavefront_compatibility(props.warpSize);
        return Result<void>::make_value();
    }
    Result<std::vector<ParticleState>> integrate(const std::vector<ParticleState>& particles,const IntegrationParams& params) override {
        integration_=true; params_=params; count_=static_cast<std::uint32_t>(particles.size());
        std::vector<ParticleState> out(particles.size());
        const auto bytes=particles.size()*sizeof(ParticleState);
        const auto r=provider_.execute_or_fallback(reinterpret_cast<const std::uint8_t*>(particles.data()),bytes,
                                                  reinterpret_cast<std::uint8_t*>(out.data()),bytes);
        if(!r) return translate<std::vector<ParticleState>>(r.error());
        return Result<std::vector<ParticleState>>::make_value(std::move(out));
    }
    Result<std::vector<BroadPhasePair>> broadphase(const std::vector<Aabb3f>& boxes,std::uint32_t cap) override {
        integration_=false; count_=static_cast<std::uint32_t>(boxes.size()); cap_=cap;
        std::vector<std::uint8_t> raw(sizeof(std::uint32_t)+static_cast<std::size_t>(cap)*sizeof(BroadPhasePair));
        const auto r=provider_.execute_or_fallback(reinterpret_cast<const std::uint8_t*>(boxes.data()),boxes.size()*sizeof(Aabb3f),
                                                  raw.data(),raw.size());
        if(!r) return translate<std::vector<BroadPhasePair>>(r.error());
        std::uint32_t actual=0;
        std::memcpy(&actual,raw.data(),sizeof(actual));
        if(actual>cap) return Result<std::vector<BroadPhasePair>>::make_error({PhysicsErrorCode::CapacityExceeded,"Device pair capacity exceeded.",0});
        std::vector<BroadPhasePair> out(actual);
        if(actual) std::memcpy(out.data(),raw.data()+sizeof(actual),out.size()*sizeof(BroadPhasePair));
        return Result<std::vector<BroadPhasePair>>::make_value(std::move(out));
    }
private:
    bool integration_{true};
    std::uint32_t count_{0},cap_{0};
    IntegrationParams params_{};
    mtb::hip::MtbHipComputeProvider provider_;
};
}
Result<std::unique_ptr<PhysicsDeviceExecutor>> make_native_physics_executor(const AdapterConfig& config,PhysicsAdapterTelemetry& telemetry) {
    try {
        auto device=std::make_unique<NativeExecutor>();
        const auto r=device->open(config,telemetry);
        if(!r) return Result<std::unique_ptr<PhysicsDeviceExecutor>>::make_error(r.error());
        return Result<std::unique_ptr<PhysicsDeviceExecutor>>::make_value(std::move(device));
    } catch(...) {
        return Result<std::unique_ptr<PhysicsDeviceExecutor>>::make_error({PhysicsErrorCode::DeviceFailure,"Native physics initialization failed.",0});
    }
}
} // namespace mtb::physics::hip_adapter
