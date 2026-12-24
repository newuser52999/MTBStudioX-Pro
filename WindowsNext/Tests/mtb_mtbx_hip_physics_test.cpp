#include "../Source/Core/mtb_mtbx_hip_physics.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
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
    enum class Mode { Normal, Failure, Throw, BadParticle, MoveStatic, BadPair, DuplicatePair, MissingPair, EmptyPairs, TruncatedPairs, OverCap };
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
        if(mode==Mode::TruncatedPairs)
            return Result<std::vector<BroadPhasePair>>::make_value({{0,1},{0,2}});
        PhysicsLimits l{}; l.max_output_pairs=cap;
        auto r=broadphase_collide_cpu_reference(in,l);
        if(!r) return r;
        auto& p=r.value(); std::reverse(p.begin(),p.end());
        if(mode==Mode::BadPair) p[0]={0,3};
        if(mode==Mode::DuplicatePair) p[1]=p[0];
        if(mode==Mode::MissingPair) p.pop_back();
        if(mode==Mode::EmptyPairs) p.clear();
        if(mode==Mode::OverCap) p.resize(static_cast<std::size_t>(cap)+1u,{0,1});
        return r;
    }
};
// Independent, ID-ordered oracle using the separating-axis complement.
// Test fixtures are deliberately small enough for exhaustive comparison.
std::vector<BroadPhasePair> oracle_pairs(const std::vector<Aabb3f>& bounds) {
    std::vector<BroadPhasePair> out;
    const auto n=static_cast<std::uint32_t>(bounds.size());
    for(std::uint32_t i=0;i<n;++i)
        for(std::uint32_t j=i+1;j<n;++j) {
            const auto& a=bounds[i]; const auto& b=bounds[j];
            if(!(a.max_pt.x<b.min_pt.x || b.max_pt.x<a.min_pt.x ||
                 a.max_pt.y<b.min_pt.y || b.max_pt.y<a.min_pt.y ||
                 a.max_pt.z<b.min_pt.z || b.max_pt.z<a.min_pt.z))
                out.push_back({i,j});
        }
    return out;
}
std::uint64_t oracle_comparisons=0;
void check_oracle(const std::vector<Aabb3f>& bounds) {
    const auto expected=oracle_pairs(bounds);
    const auto n=static_cast<std::uint64_t>(bounds.size());
    oracle_comparisons+=n<2?0u:n*(n-1u)/2u;
    const auto result=broadphase_collide_cpu_reference(bounds);
    CHECK(result && result.value()==expected);
}
std::vector<Aabb3f> axis_fixture(unsigned axis,std::uint32_t count) {
    std::vector<Aabb3f> b;
    b.reserve(count);
    // Scramble the spatial traversal relative to body IDs by reversing the
    // coordinates, and exercise inclusive touching plus coincident boxes.
    for(std::uint32_t i=0;i<count;++i) {
        const auto coord=static_cast<float>((count-1u-i)/2u)*3.0f;
        Aabb3f box{{-2,-2,-2},{2,2,2}};
        if(axis==0u) { box.min_pt.x=coord; box.max_pt.x=coord+1.0f; }
        else if(axis==1u) { box.min_pt.y=coord; box.max_pt.y=coord+1.0f; }
        else { box.min_pt.z=coord; box.max_pt.z=coord+1.0f; }
        b.push_back(box);
    }
    return b;
}
void sweep_oracles() {
    check_oracle({});
    check_oracle({{{-0.0f,0,0},{0.0f,0,0}}});
    std::vector<Aabb3f> exhaustive;
    // All 6 valid closed intervals on each axis from {-1,0,1}:
    // 216 boxes with 23,220 unordered pair comparisons.
    for(int x=-1;x<=1;++x) for(int X=x;X<=1;++X)
        for(int y=-1;y<=1;++y) for(int Y=y;Y<=1;++Y)
            for(int z=-1;z<=1;++z) for(int Z=z;Z<=1;++Z)
                exhaustive.push_back({{static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)},
                                      {static_cast<float>(X),static_cast<float>(Y),static_cast<float>(Z)}});
    check_oracle(exhaustive);
    std::reverse(exhaustive.begin(),exhaustive.end());
    check_oracle(exhaustive);
    for(unsigned axis=0;axis<3u;++axis) {
        auto b=axis_fixture(axis,128u);
        check_oracle(b);
        const auto expected=oracle_pairs(b);
        CHECK(expected.size()==64u);
        PhysicsLimits limit{};
        limit.max_output_pairs=64;
        CHECK(broadphase_collide_cpu_reference(b,limit).value()==expected);
        limit.max_output_pairs=63;
        CHECK(err(broadphase_collide_cpu_reference(b,limit),PhysicsErrorCode::CapacityExceeded));
        limit.max_candidate_pairs=8127u; // 128*127/2 = 8128
        CHECK(err(broadphase_collide_cpu_reference(b,limit),PhysicsErrorCode::CapacityExceeded));
        // A valid-but-incomplete result on the sweep path, not just tiny N.
        MtbxHipPhysicsAdapter adapter;
        auto dev=std::make_unique<Simulated>(); auto* mock=dev.get();
        CHECK(adapter.initialize_simulated({},std::move(dev)));
        CHECK(adapter.detect_broadphase_pairs(b).value()==expected);
        mock->mode=Simulated::Mode::MissingPair;
        const auto repaired=adapter.detect_broadphase_pairs(b);
        CHECK(repaired && repaired.value()==expected);
        CHECK(adapter.telemetry().device_failures==1 &&
              adapter.telemetry().last_execution_path==PhysicsExecutionPath::CpuReferenceFallback);
    }

    std::uint32_t state=0xd00df00du;
    const auto next=[&]() { state=state*1664525u+1013904223u; return state; };
    const auto coord=[&]() { return static_cast<float>(static_cast<int>(next()%97u)-48); };
    const auto extent=[&]() { return static_cast<float>(next()%12u); };
    // Include N=32/33 branch crossover, sparse, dense and mixed axis layouts.
    for(std::uint32_t trial=0;trial<256u;++trial) {
        std::vector<Aabb3f> b;
        const auto n=trial<2u?32u+trial:next()%161u;
        b.reserve(n);
        for(std::uint32_t i=0;i<n;++i) {
            Vec3f lo{coord(),coord(),coord()};
            Vec3f hi{lo.x+extent(),lo.y+extent(),lo.z+extent()};
            if(trial%4u==0u) { lo.x=-20; hi.x=20; }
            if(trial%7u==0u) { lo.z=-20; hi.z=20; }
            b.push_back({lo,hi});
        }
        check_oracle(b);
    }
    const auto hi=(std::numeric_limits<float>::max)();
    const auto tiny=(std::numeric_limits<float>::denorm_min)();
    const std::array<float,9> endpoints{-hi,std::nextafter(-hi,0.0f),-1.0f,-tiny,-0.0f,
        tiny,1.0f,std::nextafter(hi,0.0f),hi};
    std::vector<Aabb3f> extremes;
    for(std::size_t i=0;i<endpoints.size();++i)
        for(std::size_t j=i;j<endpoints.size();++j)
            extremes.push_back({{endpoints[i],-tiny,-0.0f},{endpoints[j],tiny,0.0f}});
    check_oracle(extremes);
    std::reverse(extremes.begin(),extremes.end());
    check_oracle(extremes);
    // Zero-candidate early return on the third axis, despite full x/y overlap.
    auto disjoint=axis_fixture(2u,128u);
    for(std::size_t i=0;i<disjoint.size();++i) {
        disjoint[i].min_pt.z=static_cast<float>(i)*2.0f;
        disjoint[i].max_pt.z=disjoint[i].min_pt.z;
    }
    check_oracle(disjoint);
    CHECK(oracle_pairs(disjoint).empty());
    // Equality across endpoints (including signed zero) must not be pruned.
    auto touching=axis_fixture(2u,128u);
    for(std::size_t i=0;i<touching.size();++i) {
        touching[i].min_pt.z=static_cast<float>(i);
        touching[i].max_pt.z=static_cast<float>(i+1u);
    }
    check_oracle(touching);
    CHECK(oracle_pairs(touching).size()==127u);
}
#if defined(MTB_MTBX_BROADPHASE_BENCHMARK)
void benchmark_case(const char* name,const std::vector<Aabb3f>& b) {
    using Clock=std::chrono::steady_clock;
    std::array<double,5> brute_ms{},sweep_ms{};
    for(std::size_t i=0;i<brute_ms.size();++i) {
        const auto start=Clock::now();
        const auto expected=oracle_pairs(b);
        const auto mid=Clock::now();
        const auto actual=broadphase_collide_cpu_reference(b);
        const auto end=Clock::now();
        CHECK(actual && actual.value()==expected);
        brute_ms[i]=std::chrono::duration<double,std::milli>(mid-start).count();
        sweep_ms[i]=std::chrono::duration<double,std::milli>(end-mid).count();
    }
    std::sort(brute_ms.begin(),brute_ms.end());
    std::sort(sweep_ms.begin(),sweep_ms.end());
    std::cout<<"BENCH "<<name<<" n="<<b.size()<<" pairs="<<oracle_pairs(b).size()
             <<" brute_ms="<<brute_ms[2]<<" adaptive_ms="<<sweep_ms[2]
             <<" ratio="<<brute_ms[2]/sweep_ms[2]<<'\n';
}
void benchmark() {
    benchmark_case("x-sparse",axis_fixture(0u,4000u));
    benchmark_case("y-sparse",axis_fixture(1u,4000u));
    benchmark_case("z-sparse",axis_fixture(2u,4000u));
    std::vector<Aabb3f> grid;
    grid.reserve(4000u);
    for(std::uint32_t i=0;i<4000u;++i) {
        const auto id=i*3571u%4000u;
        const auto x=static_cast<float>(id%20u),y=static_cast<float>(id/20u%20u),
            z=static_cast<float>(id/400u);
        grid.push_back({{x,y,z},{x+1.25f,y+1.25f,z+1.25f}});
    }
    benchmark_case("grid",grid);
    benchmark_case("dense",std::vector<Aabb3f>(512u,{{0,0,0},{1,1,1}}));
}
#endif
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
    for(const auto mode:{Simulated::Mode::Failure,Simulated::Mode::Throw,Simulated::Mode::BadPair,Simulated::Mode::DuplicatePair,Simulated::Mode::MissingPair,Simulated::Mode::EmptyPairs,Simulated::Mode::OverCap}) {
        m->mode=mode; const auto result=a.detect_broadphase_pairs(boxes());
        CHECK(result && result.value()==sorted.value());
        CHECK(a.telemetry().last_execution_path==PhysicsExecutionPath::CpuReferenceFallback);
    }
    CHECK(a.telemetry().device_failures==11 && a.telemetry().cpu_fallback_steps==11);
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
    m->mode=Simulated::Mode::TruncatedPairs;
    CHECK(err(a.detect_broadphase_pairs(boxes()),PhysicsErrorCode::InvalidOutput));
    CHECK(a.telemetry().broadphase_queries==0 && a.telemetry().last_execution_path==PhysicsExecutionPath::None);
    a.shutdown();
    cfg.allow_cpu_fallback=true;
    auto truncated=std::make_unique<Simulated>();
    truncated->mode=Simulated::Mode::TruncatedPairs;
    CHECK(a.initialize_simulated(cfg,std::move(truncated)));
    CHECK(err(a.detect_broadphase_pairs(boxes()),PhysicsErrorCode::CapacityExceeded));
    CHECK(a.telemetry().device_failures==1 && a.telemetry().broadphase_queries==0);
    a.shutdown();
    cfg={}; cfg.limits.max_candidate_pairs=2;
    auto mock2=std::make_unique<Simulated>(); auto* m2=mock2.get();
    CHECK(a.initialize_simulated(cfg,std::move(mock2)));
    CHECK(err(a.detect_broadphase_pairs(boxes()),PhysicsErrorCode::CapacityExceeded));
    CHECK(m2->queries==0);
}
}
int main() {
    wave_and_validation(); cpu_and_mock(); strict_and_capacity(); sweep_oracles();
#if defined(MTB_MTBX_BROADPHASE_BENCHMARK)
    benchmark();
#endif
    std::cout<<"PASS: "<<checks<<" MTBX physics checks (CPU/simulated), "
             <<oracle_comparisons<<" oracle pair comparisons\n";
}
