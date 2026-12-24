#include "../Source/Core/mtb_mtbx_hip_physics.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace mtb::physics::hip_adapter;
namespace {
unsigned checks=0;
void check(bool b,const char* expr,int line) {
    ++checks;
    if(!b) { std::cerr<<"FAIL "<<line<<": "<<expr<<'\n'; std::exit(1); }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)),#__VA_ARGS__,__LINE__)
template<class T> bool err(const Result<T>& r,PhysicsErrorCode c) { return !r && r.error().code==c; }
bool eq(Vec3f a,Vec3f b) { return a.x==b.x && a.y==b.y && a.z==b.z; }
bool same(const std::vector<ParticleState>& a,const std::vector<ParticleState>& b) {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i)
        if(!eq(a[i].position,b[i].position) || !eq(a[i].velocity,b[i].velocity) ||
           a[i].inverse_mass!=b[i].inverse_mass || a[i].radius!=b[i].radius) return false;
    return true;
}
std::vector<ParticleState> fixture() {
    return {{{0,0,0},{2,0,0},1,0.5f},{{3,0,0},{0,0,0},0,0.5f},
        {{9,0,0},{0,0,0},0,0.5f}};
}
IntegrationParams params() { return {1,{0,0,0},1}; }
const std::vector<BroadPhasePair> sentinel{{90,91}};
const std::vector<BroadPhasePair> contact{{0,1}};

struct Device final : PhysicsDeviceExecutor {
    enum class Fault { None, IntegrationError, QueryError, QueryThrow, InvalidPair, MissingPair, InvalidParticle };
    Fault fault{Fault::None};
    unsigned steps=0,queries=0;
    std::vector<Aabb3f> last_bounds;
    Result<std::vector<ParticleState>> integrate(const std::vector<ParticleState>& in,
            const IntegrationParams& p) override {
        ++steps;
        if(fault==Fault::IntegrationError)
            return Result<std::vector<ParticleState>>::make_error({PhysicsErrorCode::DeviceFailure,"integration",42});
        auto out=in;
        auto r=integrate_particles_cpu_reference(out,p);
        if(!r) return Result<std::vector<ParticleState>>::make_error(r.error());
        if(fault==Fault::InvalidParticle) out[0].position.x=std::numeric_limits<float>::infinity();
        return Result<std::vector<ParticleState>>::make_value(std::move(out));
    }
    Result<std::vector<BroadPhasePair>> broadphase(const std::vector<Aabb3f>& in,std::uint32_t cap) override {
        ++queries;
        last_bounds=in;
        if(fault==Fault::QueryError)
            return Result<std::vector<BroadPhasePair>>::make_error({PhysicsErrorCode::DeviceFailure,"query",73});
        if(fault==Fault::QueryThrow) throw std::runtime_error("query failure");
        if(fault==Fault::InvalidPair)
            return Result<std::vector<BroadPhasePair>>::make_value({{0,2}});
        if(fault==Fault::MissingPair)
            return Result<std::vector<BroadPhasePair>>::make_value({});
        PhysicsLimits l{}; l.max_output_pairs=cap;
        return broadphase_collide_cpu_reference(in,l);
    }
};
void cpu_frames() {
    MtbxHipPhysicsAdapter adapter;
    auto p=fixture(); auto pairs=sentinel; const auto original=p;
    CHECK(err(adapter.step_frame(p,params(),pairs),PhysicsErrorCode::InvalidState));
    CHECK(same(p,original) && pairs==sentinel);
    AdapterConfig cfg{}; cfg.prefer_hip=false;
    CHECK(adapter.initialize(cfg));
    auto r=adapter.step_frame(p,params(),pairs);
    CHECK(r && r.value().integration_path==PhysicsExecutionPath::CpuReferenceFallback);
    CHECK(r.value().broadphase_path==PhysicsExecutionPath::CpuReferenceFallback);
    CHECK(p[0].position.x==2 && eq(p[1].position,original[1].position) && pairs==contact);
    CHECK(adapter.telemetry().committed_frame_steps==1 && adapter.telemetry().rolled_back_frame_steps==0);
    r=adapter.step_frame(p,params(),pairs);
    CHECK(r && p[0].position.x==4 && pairs==contact);
    r=adapter.step_frame(p,params(),pairs);
    CHECK(r && p[0].position.x==6 && pairs.empty());
    CHECK(adapter.telemetry().committed_frame_steps==3);
    // Candidate overflow rejected before mutating particles or pairs.
    adapter.shutdown(); cfg.limits.max_candidate_pairs=2;
    CHECK(adapter.initialize(cfg));
    p=fixture(); pairs=sentinel;
    CHECK(err(adapter.step_frame(p,params(),pairs),PhysicsErrorCode::CapacityExceeded));
    CHECK(same(p,original) && pairs==sentinel && adapter.telemetry().integration_steps==0);
    adapter.shutdown(); cfg.limits={}; cfg.limits.max_output_pairs=1;
    CHECK(adapter.initialize(cfg));
    auto dense=fixture(); dense[1].position.x=2; dense[2].position.x=2;
    const auto before=dense;
    CHECK(err(adapter.step_frame(dense,params(),pairs),PhysicsErrorCode::CapacityExceeded));
    CHECK(same(dense,before) && pairs==sentinel);
    CHECK(adapter.telemetry().committed_frame_steps==0 && adapter.telemetry().rolled_back_frame_steps==1);
    CHECK(adapter.telemetry().integration_steps==1 && adapter.telemetry().broadphase_queries==0);
    CHECK(adapter.telemetry().last_execution_path==PhysicsExecutionPath::None);
}
void device_faults(bool fallback) {
    MtbxHipPhysicsAdapter adapter;
    AdapterConfig cfg{}; cfg.allow_cpu_fallback=fallback;
    auto device=std::make_unique<Device>(); auto* mock=device.get();
    CHECK(adapter.initialize_simulated(cfg,std::move(device)));
    const auto original=fixture();
    for(auto fault:{Device::Fault::None,Device::Fault::IntegrationError,Device::Fault::InvalidParticle,
                    Device::Fault::QueryError,Device::Fault::QueryThrow,Device::Fault::InvalidPair,Device::Fault::MissingPair}) {
        mock->fault=fault;
        auto p=original; auto pairs=sentinel;
        const auto t=adapter.telemetry();
        const auto queries=mock->queries;
        const auto r=adapter.step_frame(p,params(),pairs);
        const auto& after=adapter.telemetry();
        CHECK(after.hip_operations==0);
        const bool first=fault==Device::Fault::IntegrationError || fault==Device::Fault::InvalidParticle;
        if(fault==Device::Fault::None || fallback) {
            CHECK(r && pairs==contact && p[0].position.x==2 && eq(p[1].position,original[1].position));
            CHECK(after.committed_frame_steps==t.committed_frame_steps+1);
            CHECK(after.rolled_back_frame_steps==t.rolled_back_frame_steps);
            CHECK(r.value().integration_path==(first?PhysicsExecutionPath::CpuReferenceFallback:PhysicsExecutionPath::SimulatedDevice));
            CHECK(r.value().broadphase_path==((fault!=Device::Fault::None && !first)?
                PhysicsExecutionPath::CpuReferenceFallback:PhysicsExecutionPath::SimulatedDevice));
            CHECK(mock->queries==queries+1);
            CHECK(mock->last_bounds.size()==3 && mock->last_bounds[0].min_pt.x==1.5f && mock->last_bounds[0].max_pt.x==2.5f);
        } else {
            CHECK(!r && same(p,original) && pairs==sentinel);
            CHECK(after.committed_frame_steps==t.committed_frame_steps);
            CHECK(after.rolled_back_frame_steps==t.rolled_back_frame_steps+(first?0u:1u));
            CHECK(after.last_execution_path==PhysicsExecutionPath::None);
            CHECK(mock->queries==queries+(first?0u:1u));
            if(fault==Device::Fault::QueryError) CHECK(r.error().native_code==73);
            if(fault==Device::Fault::MissingPair) CHECK(r.error().code==PhysicsErrorCode::InvalidOutput);
        }
    }
}
void boundaries() {
    MtbxHipPhysicsAdapter adapter;
    auto device=std::make_unique<Device>(); auto* mock=device.get();
    CHECK(adapter.initialize_simulated({},std::move(device)));
    std::vector<ParticleState> p; auto pairs=sentinel;
    auto r=adapter.step_frame(p,params(),pairs);
    CHECK(r && pairs.empty() && r.value().integration_path==PhysicsExecutionPath::None &&
          r.value().broadphase_path==PhysicsExecutionPath::None);
    CHECK(mock->steps==0 && mock->queries==0 && adapter.telemetry().committed_frame_steps==0);
    p={fixture()[0]}; pairs=sentinel;
    r=adapter.step_frame(p,params(),pairs);
    CHECK(r && pairs.empty() && p[0].position.x==2);
    CHECK(r.value().integration_path==PhysicsExecutionPath::SimulatedDevice && r.value().broadphase_path==PhysicsExecutionPath::None);
    CHECK(mock->steps==1 && mock->queries==0 && adapter.telemetry().committed_frame_steps==1);
    p=fixture(); auto original=p; pairs=sentinel;
    auto bad=params(); bad.dt_sec=0;
    CHECK(err(adapter.step_frame(p,bad,pairs),PhysicsErrorCode::InvalidStepParameters) && same(p,original) && pairs==sentinel);
    CHECK(mock->steps==1 && mock->queries==0);
    p[1].radius=-1; original=p;
    CHECK(err(adapter.step_frame(p,params(),pairs),PhysicsErrorCode::InvalidArgument) && same(p,original) && pairs==sentinel);
    CHECK(mock->steps==1 && mock->queries==0);
    const auto max=(std::numeric_limits<float>::max)();
    p={{{max,0,0},{},0,1.0f},{{0,0,0},{},0,0.25f}}; original=p;
    CHECK(err(adapter.step_frame(p,params(),pairs),PhysicsErrorCode::InvalidOutput));
    CHECK(same(p,original) && pairs==sentinel && mock->queries==0);
    CHECK(adapter.telemetry().rolled_back_frame_steps==1 && adapter.telemetry().last_execution_path==PhysicsExecutionPath::None);
    // A tiny radius at a huge finite center must not disappear in the
    // computed bounds, even when double-precision addition rounds to center.
    const float huge=1e30f;
    p={{{huge,0,0},{},0,1},{{-huge,0,0},{},0,1}};
    r=adapter.step_frame(p,params(),pairs);
    CHECK(r && pairs.empty() && mock->last_bounds.size()==2);
    CHECK(mock->last_bounds[0].min_pt.x<huge && mock->last_bounds[0].max_pt.x>huge);
    CHECK(mock->last_bounds[1].min_pt.x<-huge && mock->last_bounds[1].max_pt.x>-huge);
    // The opposite scale imbalance: center can disappear relative to radius.
    p={{{1,0,0},{},0,huge},{{-1,0,0},{},0,huge}};
    r=adapter.step_frame(p,params(),pairs);
    CHECK(r && pairs==contact);
    CHECK(mock->last_bounds[0].max_pt.x>huge && mock->last_bounds[0].min_pt.x<=-huge);
    CHECK(mock->last_bounds[1].min_pt.x<-huge && mock->last_bounds[1].max_pt.x>=huge);
    // Exact boundary/degenerate touching, conservative outward rounding.
    p={{{1,0,0},{},0,0.0f},{{1,0,0},{},0,1e-9f}};
    CHECK(adapter.step_frame(p,params(),pairs) && pairs==contact);
    CHECK(mock->last_bounds[0].min_pt.x==1 && mock->last_bounds[0].max_pt.x==1);
    CHECK(mock->last_bounds[1].min_pt.x<1 && mock->last_bounds[1].max_pt.x>1);
}
void candidate_preflight() {
    MtbxHipPhysicsAdapter adapter;
    auto d=std::make_unique<Device>(); auto* mock=d.get();
    AdapterConfig cfg{}; cfg.limits.max_candidate_pairs=2;
    CHECK(adapter.initialize_simulated(cfg,std::move(d)));
    auto p=fixture(); const auto before=p; auto pairs=sentinel;
    CHECK(err(adapter.step_frame(p,params(),pairs),PhysicsErrorCode::CapacityExceeded));
    CHECK(same(p,before) && pairs==sentinel && mock->steps==0 && mock->queries==0);
}
}
int main() {
    cpu_frames(); device_faults(false); device_faults(true); boundaries(); candidate_preflight();
    std::cout<<"PASS: "<<checks<<" MTBX frame transaction checks (CPU/simulated)\n";
}
