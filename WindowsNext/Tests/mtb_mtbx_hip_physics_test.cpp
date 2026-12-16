#include "../Source/Core/mtb_mtbx_hip_physics.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace mtb::physics::hip_adapter;
namespace {
unsigned checks=0;
void check(bool c,const char* e,int line) { ++checks; if(!c) { std::cerr<<"FAIL "<<line<<": "<<e<<'\n'; std::exit(1); } }
#define CHECK(x) check(static_cast<bool>(x),#x,__LINE__)
template<class T> bool err(const Result<T>& r,PhysicsErrorCode c) { return !r && r.error().code==c; }
bool eq(Vec3f a,Vec3f b) { return a.x==b.x && a.y==b.y && a.z==b.z; }
bool same(const std::vector<ParticleState>& a,const std::vector<ParticleState>& b) {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i)
        if(!eq(a[i].position,b[i].position)||!eq(a[i].velocity,b[i].velocity)||a[i].radius!=b[i].radius||a[i].inverse_mass!=b[i].inverse_mass) return false;
    return true;
}
std::vector<ParticleState> particles() {
    return {{{0,10,0},{2,0,0},1,0.25f},{{5,20,1},{0,1,0},0,0.5f}};
}
std::vector<Aabb3f> boxes() {
    return {{{0,0,0},{2,2,2}},{{1,1,1},{3,3,3}},{{2,2,2},{4,4,4}},{{10,10,10},{11,11,11}}};
}
struct Simulated final:PhysicsDeviceExecutor {
    enum class Mode { Normal, Failure, Throw, BadParticle, MoveStatic, BadPair, DuplicatePair, OverCap };
    Mode mode{Mode::Normal};
    unsigned integrates=0,queries=0;
    Result<std::vector<ParticleState>> integrate(const std::vector<ParticleState>& in,const IntegrationParams& params) override {
        ++integrates;
        if(mode==Mode::Throw) throw std::runtime_error("simulated failure");
        if(mode==Mode::Failure) return Result<std::vector<ParticleState>>::make_error({PhysicsErrorCode::DeviceFailure,"simulated",3});
        auto out=in;
        const auto r=integrate_particles_cpu_reference(out,params);
        if(!r) return Result<std::vector<ParticleState>>::make_error(r.error());
        if(mode==Mode::BadParticle) out[0].position.x=std::numeric_limits<float>::infinity();
        if(mode==Mode::MoveStatic) out[1].position.y+=1;
        return Result<std::vector<ParticleState>>::make_value(std::move(out));
    }
    Result<std::vector<BroadPhasePair>> broadphase(const std::vector<Aabb3f>& in,std::uint32_t cap) override {
        ++queries;
        if(mode==Mode::Throw) throw std::runtime_error("simulated failure");
        if(mode==Mode::Failure) return Result<std::vector<BroadPhasePair>>::make_error({PhysicsErrorCode::DeviceFailure,"simulated",3});
        PhysicsLimits l{}; l.max_output_pairs=cap;
        auto r=broadphase_collide_cpu_reference(in,l);
        if(!r) return r;
        auto& p=r.value(); std::reverse(p.begin(),p.end());
        if(mode==Mode::BadPair) p[0]={0,3};
        if(mode==Mode::DuplicatePair) p[1]=p[0];
        if(mode==Mode::OverCap) p.resize(static_cast<std::size_t>(cap)+1u,{0,1});
        return r;
    }
};
void wave_and_validation() {
    const auto w32=evaluate_wavefront_compatibility(32);
    const auto w64=evaluate_wavefront_compatibility(64);
    CHECK(w32.hardware_wave_mode==WavefrontMode::Wave32 && w32.wave32_compatible && w32.wave64_compatible);
    CHECK(w64.hardware_wave_mode==WavefrontMode::Wave64 && w64.wave32_compatible && w64.wave64_compatible);
    const auto odd=evaluate_wavefront_compatibility(32,96);
    CHECK(odd.wave32_compatible && !odd.wave64_compatible);
    CHECK(!evaluate_wavefront_compatibility(64,0).wave64_compatible);
    CHECK(!evaluate_wavefront_compatibility(64,2048).wave64_compatible);
    CHECK(evaluate_wavefront_compatibility(0).hardware_wave_mode==WavefrontMode::Unknown);
    auto p=particles(); const auto original=p;
    p[1].radius=-1;
    CHECK(err(integrate_particles_cpu_reference(p,{}),PhysicsErrorCode::InvalidArgument));
    CHECK(eq(p[0].position,original[0].position) && eq(p[0].velocity,original[0].velocity));
    p=original;
    IntegrationParams bad{}; bad.dt_sec=0;
    CHECK(err(integrate_particles_cpu_reference(p,bad),PhysicsErrorCode::InvalidStepParameters) && same(p,original));
    bad.dt_sec=std::numeric_limits<float>::max();
    bad.gravity={0,std::numeric_limits<float>::max(),0};
    CHECK(err(integrate_particles_cpu_reference(p,bad),PhysicsErrorCode::InvalidOutput) && same(p,original));
    PhysicsLimits limits{}; limits.max_particles=1;
    CHECK(err(integrate_particles_cpu_reference(p,{},limits),PhysicsErrorCode::CapacityExceeded));
    auto b=boxes(); b[3].min_pt.x=12;
    CHECK(err(broadphase_collide_cpu_reference(b),PhysicsErrorCode::InvalidArgument));
    limits={}; limits.max_candidate_pairs=5;
    CHECK(err(broadphase_collide_cpu_reference(boxes(),limits),PhysicsErrorCode::CapacityExceeded));
    limits={}; limits.max_output_pairs=2;
    CHECK(err(broadphase_collide_cpu_reference(boxes(),limits),PhysicsErrorCode::CapacityExceeded));
    limits.max_output_pairs=3;
    const auto exact=broadphase_collide_cpu_reference(boxes(),limits);
    CHECK(exact && exact.value().size()==3);
    CHECK((exact.value()[0]==BroadPhasePair{0,1} && exact.value()[1]==BroadPhasePair{0,2} && exact.value()[2]==BroadPhasePair{1,2}));
    const std::vector<Aabb3f> disjoint{{{0,0,0},{1,1,1}},{{2,2,2},{3,3,3}}};
    CHECK(broadphase_collide_cpu_reference(disjoint).value().empty());
}
void cpu_and_mock() {
    MtbxHipPhysicsAdapter a;
    auto p=particles();
    CHECK(err(a.step_particles(p,{}),PhysicsErrorCode::InvalidState));
    AdapterConfig cfg{}; cfg.prefer_hip=false;
    CHECK(a.initialize(cfg));
    CHECK(a.telemetry().active_path==PhysicsExecutionPath::CpuReferenceFallback);
    CHECK(a.telemetry().wavefront.hardware_wave_mode==WavefrontMode::Unknown);
    IntegrationParams params{}; params.dt_sec=0.05f; params.gravity={0,-10,0}; params.linear_damping=1;
    CHECK(a.step_particles(p,params));
    CHECK(std::fabs(p[0].position.x-0.1f)<1e-5f && std::fabs(p[0].position.y-9.975f)<1e-5f);
    CHECK(eq(p[1].position,particles()[1].position) && eq(p[1].velocity,particles()[1].velocity));
    CHECK(a.telemetry().last_execution_path==PhysicsExecutionPath::CpuReferenceFallback);
    CHECK(a.telemetry().integration_steps==1 && a.telemetry().cpu_fallback_steps==1);
    CHECK(a.detect_broadphase_pairs(boxes()).value().size()==3);
    CHECK(a.telemetry().broadphase_queries==1 && a.telemetry().hip_operations==0);
    std::vector<ParticleState> empty;
    CHECK(a.step_particles(empty,params) && a.telemetry().last_execution_path==PhysicsExecutionPath::None);
    CHECK(a.telemetry().integration_steps==1);
    a.shutdown();
    auto mock=std::make_unique<Simulated>(); auto* m=mock.get();
    CHECK(a.initialize_simulated({},std::move(mock)));
    auto expected=particles(); CHECK(integrate_particles_cpu_reference(expected,params));
    p=particles(); CHECK(a.step_particles(p,params) && same(p,expected));
    const auto sorted=a.detect_broadphase_pairs(boxes());
    CHECK(sorted && sorted.value()==broadphase_collide_cpu_reference(boxes()).value());
    CHECK(a.telemetry().simulated_operations==2 && a.telemetry().hip_operations==0);
    for(const auto mode:{Simulated::Mode::Failure,Simulated::Mode::Throw,Simulated::Mode::BadParticle,Simulated::Mode::MoveStatic}) {
        m->mode=mode; p=particles();
        CHECK(a.step_particles(p,params) && same(p,expected)); // exactly one tick
        CHECK(a.telemetry().last_execution_path==PhysicsExecutionPath::CpuReferenceFallback);
    }
    for(const auto mode:{Simulated::Mode::Failure,Simulated::Mode::Throw,Simulated::Mode::BadPair,Simulated::Mode::DuplicatePair,Simulated::Mode::OverCap}) {
        m->mode=mode; const auto result=a.detect_broadphase_pairs(boxes());
        CHECK(result && result.value()==sorted.value());
        CHECK(a.telemetry().last_execution_path==PhysicsExecutionPath::CpuReferenceFallback);
    }
    CHECK(a.telemetry().device_failures==9 && a.telemetry().cpu_fallback_steps==9);
    CHECK(a.telemetry().active_path==PhysicsExecutionPath::SimulatedDevice && a.telemetry().hip_operations==0);
    const auto before=m->integrates; p[0].inverse_mass=-1;
    CHECK(err(a.step_particles(p,params),PhysicsErrorCode::InvalidArgument) && m->integrates==before);
}
void strict_and_capacity() {
    MtbxHipPhysicsAdapter a;
    AdapterConfig cfg{}; cfg.allow_cpu_fallback=false;
#if !defined(MTB_HAS_HIP_RUNTIME)
    CHECK(err(a.initialize(cfg),PhysicsErrorCode::HipUnavailable));
#endif
    auto mock=std::make_unique<Simulated>(); auto* m=mock.get();
    cfg.limits.max_output_pairs=2;
    CHECK(a.initialize_simulated(cfg,std::move(mock)));
    auto p=particles(); const auto original=p;
    m->mode=Simulated::Mode::BadParticle;
    CHECK(err(a.step_particles(p,{}),PhysicsErrorCode::InvalidOutput) && same(p,original));
    m->mode=Simulated::Mode::Failure;
    auto fail=a.step_particles(p,{});
    CHECK(err(fail,PhysicsErrorCode::DeviceFailure) && fail.error().native_code==3 && same(p,original));
    CHECK(a.telemetry().last_execution_path==PhysicsExecutionPath::None);
    m->mode=Simulated::Mode::Normal;
    CHECK(err(a.detect_broadphase_pairs(boxes()),PhysicsErrorCode::CapacityExceeded));
    CHECK(a.telemetry().broadphase_queries==0 && a.telemetry().integration_steps==0);
    CHECK(a.telemetry().cpu_fallback_steps==0);
    a.shutdown();
    cfg={}; cfg.limits.max_candidate_pairs=2;
    auto mock2=std::make_unique<Simulated>(); auto* m2=mock2.get();
    CHECK(a.initialize_simulated(cfg,std::move(mock2)));
    CHECK(err(a.detect_broadphase_pairs(boxes()),PhysicsErrorCode::CapacityExceeded));
    CHECK(m2->queries==0);
}
}
int main() { wave_and_validation(); cpu_and_mock(); strict_and_capacity(); std::cout<<"PASS: "<<checks<<" MTBX physics checks (CPU/simulated)\n"; }
