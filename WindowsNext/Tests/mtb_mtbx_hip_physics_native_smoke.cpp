// Native acceptance gate: run separately on Wave32 and Wave64 AMD hardware.
// No CPU or simulated fallback is permitted.
#include "../Source/Core/mtb_mtbx_hip_physics.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace mtb::physics::hip_adapter;
namespace {
void require(bool okay,const char* what) {
    if(!okay) { std::cerr<<"FAIL: "<<what<<'\n'; std::exit(1); }
}
bool near(float a,float b) { return std::fabs(a-b)<=1e-5f*(1.0f+std::fabs(b)); }
bool near(Vec3f a,Vec3f b) { return near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z); }
}
int main(int argc,char** argv) {
    AdapterConfig cfg{};
    cfg.allow_cpu_fallback=false;
    WavefrontMode expected=WavefrontMode::Unknown;
    for(int i=1;i<argc;++i) {
        const std::string_view arg(argv[i]);
        if(arg=="--gfx1150") cfg.require_gfx1150=true;
        else if(arg=="--wave32") expected=WavefrontMode::Wave32;
        else if(arg=="--wave64") expected=WavefrontMode::Wave64;
        else require(false,"unknown argument");
    }
    cfg.limits.max_output_pairs=8;
    MtbxHipPhysicsAdapter adapter;
    const auto init=adapter.initialize(cfg);
    if(!init) { std::cerr<<init.error().message<<'\n'; return 2; }
    const auto& t=adapter.telemetry();
    require(t.hip_sdk_compiled,"native HIP build");
    require(t.active_path==PhysicsExecutionPath::HipGfx1150 || t.active_path==PhysicsExecutionPath::HipGenericAmd,"real device route");
    require(t.wavefront.hardware_wave_mode!=WavefrontMode::Unknown,"reported hardware wave size");
    require(expected==WavefrontMode::Unknown || t.wavefront.hardware_wave_mode==expected,"expected hardware wave size");
    require(!cfg.require_gfx1150 || t.active_path==PhysicsExecutionPath::HipGfx1150,"gfx1150 route");

    // Partial final workgroup, mixed static and dynamic particles.
    std::vector<ParticleState> actual(257);
    for(std::size_t i=0;i<actual.size();++i) {
        actual[i].position={static_cast<float>(i),10,0};
        actual[i].velocity={2,0,-1};
        if(i%7==0) actual[i].inverse_mass=0;
    }
    auto ref=actual;
    IntegrationParams params{};
    require(integrate_particles_cpu_reference(ref,params).has_value(),"CPU reference");
    require(adapter.step_particles(actual,params).has_value(),"native particle step");
    for(std::size_t i=0;i<actual.size();++i)
        require(near(actual[i].position,ref[i].position) && near(actual[i].velocity,ref[i].velocity),"particle parity");
    require(t.hip_operations==1 && t.last_execution_path==t.active_path,"native integration telemetry");

    std::vector<Aabb3f> boxes{
        {{0,0,0},{2,2,2}},{{1,1,1},{3,3,3}},{{2,2,2},{4,4,4}},{{10,10,10},{11,11,11}}
    };
    const auto gpu=adapter.detect_broadphase_pairs(boxes);
    const auto cpu=broadphase_collide_cpu_reference(boxes,cfg.limits);
    require(gpu && cpu && gpu.value()==cpu.value() && gpu.value().size()==3,"ordered broadphase parity");
    require(t.hip_operations==2,"native broadphase telemetry");
    // Larger than one recommended workgroup: all x/z intervals overlap,
    // only two y contacts survive. This exercises the adaptive CPU
    // completeness verifier against the native device result, including
    // inclusive touching of zero-width intervals at nonadjacent body IDs.
    std::vector<Aabb3f> sparse(257);
    for(std::size_t i=0;i<sparse.size();++i) {
        const auto y=static_cast<float>(i)*4.0f;
        sparse[i]={{0,y,0},{1,y+1.0f,1}};
    }
    sparse[256]={{0,1,0},{1,1,1}};
    sparse[255]={{0,4,0},{1,4,1}};
    const std::vector<BroadPhasePair> expected_sparse{{0,256},{1,255}};
    const auto gpu_sparse=adapter.detect_broadphase_pairs(sparse);
    const auto cpu_sparse=broadphase_collide_cpu_reference(sparse,cfg.limits);
    require(gpu_sparse && cpu_sparse && gpu_sparse.value()==expected_sparse &&
            cpu_sparse.value()==expected_sparse,"native sparse completeness");
    require(t.hip_operations==3 && t.last_execution_path==t.active_path,"native sparse telemetry");

    // Dense overlaps exceed output capacity. No truncation is permitted.
    const std::vector<Aabb3f> dense(16,{{0,0,0},{1,1,1}});
    const auto exceeded=adapter.detect_broadphase_pairs(dense);
    require(!exceeded && exceeded.error().code==PhysicsErrorCode::CapacityExceeded,"native capacity overflow");
    require(t.last_execution_path==PhysicsExecutionPath::None && t.hip_operations==3 &&
            t.cpu_fallback_steps==0 && t.simulated_operations==0,"failure and fallback telemetry");
    std::cout<<"PASS: native MTBX parity and overflow on "<<t.device_name<<" ("<<t.gcn_arch_name
             <<", wave "<<static_cast<unsigned>(t.wavefront.hardware_wave_mode)<<")\n";
}
