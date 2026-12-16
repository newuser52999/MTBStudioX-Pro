#include "../Source/Core/mtbx_hip_broadphase.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <random>

namespace {
using namespace mtb::mtbx;
using namespace mtb::hip;
unsigned checks=0, failures=0;
void check(bool ok,const char* what,int line) {
    ++checks;
    if(!ok) { ++failures; std::cerr<<line<<": "<<what<<'\n'; }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)),#__VA_ARGS__,__LINE__)
BroadphaseAabb box(float x,float y=0,float z=0,float width=1) {
    return {{x,y,z},{x+width,y+width,z+width}};
}
std::vector<BroadphasePair> oracle(const std::vector<BroadphaseAabb>& a) {
    std::vector<BroadphasePair> out;
    for(std::size_t i=0;i<a.size();++i)
        for(std::size_t j=i+1;j<a.size();++j)
            if(a[i].min[0]<=a[j].max[0] && a[j].min[0]<=a[i].max[0] &&
               a[i].min[1]<=a[j].max[1] && a[j].min[1]<=a[i].max[1] &&
               a[i].min[2]<=a[j].max[2] && a[j].min[2]<=a[i].max[2])
                out.push_back({static_cast<std::uint32_t>(i),static_cast<std::uint32_t>(j)});
    return out;
}
// Simulates independent wave-sized blocks executing rows in reverse order.
// No HIP execution or wave/hardware compatibility is inferred.
DeviceComputeKernel mock_kernel(unsigned wave) {
    return [wave](const void* in,std::size_t in_n,void* out,std::size_t out_n,void*) {
        auto* dst=static_cast<std::uint8_t*>(out);
        auto* src=static_cast<const std::uint8_t*>(in);
        const auto n=in_n/sizeof(BroadphaseAabb);
        for(std::size_t block=(n+wave-1)/wave;block>0;--block)
            for(unsigned lane=0;lane<wave;++lane) {
                const auto i=(block-1)*wave+lane;
                if(i>=n-1) continue;
                auto index=i*(2*n-i-1)/2;
                BroadphaseAabb a{};
                std::memcpy(&a,src+i*sizeof(a),sizeof(a));
                for(auto j=i+1;j<n;++j) {
                    if(index>=out_n) return -1;
                    BroadphaseAabb b{};
                    std::memcpy(&b,src+j*sizeof(b),sizeof(b));
                    bool overlap=true;
                    for(int k=0;k<3;++k)
                        if(a.min[k]>b.max[k] || b.min[k]>a.max[k]) overlap=false;
                    dst[index++]=overlap?std::uint8_t{2}:std::uint8_t{1};
                }
            }
        return 0;
    };
}
enum class Fault {None,Alloc,Upload,Launch,Download,Release,NoWrite,BadFlag};
class Mock final : public DeviceTransport {
public:
    Fault fault{Fault::None};
    unsigned allocations=0, releases=0, launches=0;
    int allocate(std::size_t n,void*& p) noexcept override {
        if(fault==Fault::Alloc) return 11;
        p=new(std::nothrow) std::uint8_t[n];
        if(!p) return 12;
        ++allocations; return 0;
    }
    int release(void* p) noexcept override {
        delete[] static_cast<std::uint8_t*>(p); ++releases;
        return fault==Fault::Release?13:0;
    }
    int upload(void* a,const void* b,std::size_t n) noexcept override {
        if(fault==Fault::Upload) return 14;
        std::memcpy(a,b,n); return 0;
    }
    int download(void* a,const void* b,std::size_t n) noexcept override {
        if(fault==Fault::Download) { std::memcpy(a,b,n/2); return 15; }
        std::memcpy(a,b,n); return 0;
    }
    int execute(const DeviceComputeKernel& kernel,const void* in,std::size_t n,
            void* out,std::size_t m) noexcept override {
        ++launches;
        if(fault==Fault::NoWrite) return 0;
        const auto r=kernel(in,n,out,m,nullptr);
        if(fault==Fault::Launch) return 16;
        if(fault==Fault::BadFlag) static_cast<std::uint8_t*>(out)[m-1]=99;
        return r;
    }
};
void boundaries() {
    std::size_t count=99;
    CHECK(checked_broadphase_candidates(0,count) && count==0);
    CHECK(checked_broadphase_candidates(1,count) && count==0);
    CHECK(checked_broadphase_candidates(2,count) && count==1);
    CHECK(checked_broadphase_candidates(65,count) && count==2080);
    count=123;
    CHECK(!checked_broadphase_candidates((std::numeric_limits<std::size_t>::max)(),count));
    CHECK(count==123);
    HipBroadphase bp;
    const std::vector<BroadphasePair> sentinel{{91,92}};
    auto out=sentinel;
    CHECK(bp.find_pairs({}, {},out).error==BroadphaseError::NotInitialized);
    CHECK(out==sentinel);
    ComputeConfig cfg{}; cfg.prefer_hip=false;
    CHECK(bp.initialize(cfg));
    CHECK(bp.find_pairs({}, {},out));
    CHECK(out.empty());
    CHECK(bp.compute_telemetry().cpu_fallback_operations==0);
    out=sentinel;
    CHECK(bp.find_pairs({box(0)}, {},out) && out.empty());
    const std::vector<BroadphaseAabb> a{box(0),box(1),box(0,0,2),box(0,0,0,0)};
    auto result=bp.find_pairs(a,{},out);
    CHECK(result && result.backend==ComputeBackend::CpuFallback);
    CHECK(out==oracle(a));
    CHECK(out==std::vector<BroadphasePair>({{0,1},{0,3}}));
    out=sentinel;
    CHECK(bp.find_pairs(a,{5,5},out).error==BroadphaseError::CandidateCapacity);
    CHECK(out==sentinel);
    CHECK(bp.find_pairs(a,{6,1},out).error==BroadphaseError::PairCapacity);
    CHECK(out==sentinel);
    CHECK(bp.find_pairs(a,{6,2},out) && out==oracle(a));
    CHECK(bp.find_pairs({box(0),box(10)},{1,0},out) && out.empty());
    out=sentinel;
    CHECK(bp.find_pairs(a,{1,2},out).error==BroadphaseError::InvalidLimits);
    CHECK(bp.find_pairs(a,{broadphase_hard_candidate_limit+1,1},out).error==BroadphaseError::InvalidLimits);
    CHECK(out==sentinel);
    auto bad=a; bad[0].min[1]=2;
    CHECK(bp.find_pairs(bad,{},out).error==BroadphaseError::InvalidBounds);
    bad=a; bad[2].max[0]=std::numeric_limits<float>::quiet_NaN();
    CHECK(bp.find_pairs(bad,{},out).error==BroadphaseError::InvalidBounds);
    bad=a; bad[0].min[0]=-std::numeric_limits<float>::infinity();
    CHECK(bp.find_pairs(bad,{},out).error==BroadphaseError::InvalidBounds);
    CHECK(out==sentinel);
    CHECK(bp.find_pairs(std::vector<BroadphaseAabb>(3000,box(0)),
        {broadphase_hard_candidate_limit,1},out).error==BroadphaseError::CandidateCapacity);
    CHECK(out==sentinel);
    bp.shutdown();
    CHECK(bp.find_pairs(a,{},out).error==BroadphaseError::NotInitialized);
    CHECK(out==sentinel);
}
void simulate() {
    const std::vector<BroadphaseAabb> a{box(0),box(0),box(10),box(0,1,0)};
    const std::vector<BroadphasePair> sentinel{{91,92}};
    for(bool fallback:{false,true}) {
        for(Fault f:{Fault::None,Fault::Alloc,Fault::Upload,Fault::Launch,Fault::Download,
                     Fault::Release,Fault::NoWrite,Fault::BadFlag}) {
            auto mock=std::make_shared<Mock>(); mock->fault=f;
            HipBroadphase bp(mock_kernel(32));
            ComputeConfig cfg{}; cfg.allow_cpu_fallback=fallback;
            CHECK(bp.initialize_simulated(cfg,mock));
            auto out=sentinel;
            const auto r=bp.find_pairs(a,{},out);
            const auto t=bp.compute_telemetry();
            CHECK(t.gpu_operations==0);
            CHECK(mock->allocations==mock->releases);
            if(f==Fault::None) {
                CHECK(r && r.backend==ComputeBackend::SimulatedDevice && !r.rejected_device_output);
                CHECK(out==oracle(a));
            } else if(fallback) {
                CHECK(r && r.backend==ComputeBackend::CpuFallback);
                CHECK(out==oracle(a));
                CHECK(r.rejected_device_output==(f==Fault::NoWrite || f==Fault::BadFlag));
            } else {
                CHECK(!r && r.backend==ComputeBackend::None);
                CHECK(out==sentinel);
                CHECK(r.error==((f==Fault::NoWrite||f==Fault::BadFlag)?
                    BroadphaseError::InvalidKernelOutput:BroadphaseError::ComputeFailed));
            }
            if(f!=Fault::Release) CHECK(t.allocated_bytes==0);
            else CHECK(t.release_failures==2 && t.allocated_bytes>0);
        }
    }
    HipBroadphase no_kernel;
    auto m=std::make_shared<Mock>();
    ComputeConfig cfg{}; cfg.allow_cpu_fallback=false;
    CHECK(no_kernel.initialize_simulated(cfg,m));
    auto out=sentinel;
    CHECK(no_kernel.find_pairs(a,{},out).error==BroadphaseError::ComputeFailed && out==sentinel);
    CHECK(m->launches==0);
}
void parity() {
    std::mt19937 rng(7147);
    std::uniform_int_distribution<int> coord(-8,8);
    ComputeConfig cfg{}; cfg.allow_cpu_fallback=false;
    for(unsigned wave:{32u,64u}) {
        HipBroadphase bp(mock_kernel(wave));
        CHECK(bp.initialize_simulated(cfg,std::make_shared<Mock>()));
        for(std::size_t n:{2u,3u,31u,32u,33u,63u,64u,65u,127u,128u,129u,257u}) {
            for(int trial=0;trial<12;++trial) {
                std::vector<BroadphaseAabb> a;
                for(std::size_t i=0;i<n;++i)
                    a.push_back(box(static_cast<float>(coord(rng)),static_cast<float>(coord(rng)),
                        static_cast<float>(coord(rng)),static_cast<float>(i%4)));
                std::vector<BroadphasePair> out;
                auto r=bp.find_pairs(a,{},out);
                CHECK(r && r.backend==ComputeBackend::SimulatedDevice);
                CHECK(out==oracle(a));
                CHECK(bp.compute_telemetry().gpu_operations==0);
            }
        }
    }
}
}
int main() {
    boundaries(); simulate(); parity();
    std::cout<<checks-failures<<"/"<<checks<<" checks passed (CPU and simulated transports only)\n";
    return failures==0?0:1;
}
