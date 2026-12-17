#include "../Source/Core/mtb_hip_compute_provider.hpp"
#include "../Source/Core/mtb_uma_memory_manager.hpp"
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>

namespace {
namespace hip=mtb::hip;
namespace mem=mtb::memory;
unsigned checks=0;
void check(bool success,const char* expr,int line) {
    ++checks; if(!success) { std::cerr<<"FAIL "<<line<<": "<<expr<<'\n'; std::exit(1); }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)),#__VA_ARGS__,__LINE__)
template<class T> bool err(const hip::Result<T>& r,hip::HipErrorCode c) {
    return !r && r.error().code==c;
}
std::shared_ptr<mem::MtbUmaMemoryManager> ledger(std::uint64_t total,std::uint64_t gpu) {
    auto m=std::make_shared<mem::MtbUmaMemoryManager>();
    mem::UmaManagerConfig cfg{};
    cfg.platform.physical_ram_bytes=total; cfg.platform.os_reserved_floor_bytes=0;
    cfg.platform.live_gpu_budget_bytes=gpu;
    CHECK(m->initialize(cfg));
    return m;
}
bool invert(const std::uint8_t* in,std::size_t n,std::uint8_t* out,std::size_t m) {
    if(n!=m) return false;
    for(std::size_t i=0;i<n;++i) out[i]=static_cast<std::uint8_t>(in[i]^0xffu);
    return true;
}
hip::DeviceComputeKernel mock_kernel() {
    return [](const void* in,std::size_t n,void* out,std::size_t m,void*) {
        return invert(static_cast<const std::uint8_t*>(in),n,static_cast<std::uint8_t*>(out),m)?0:1;
    };
}
struct Mock final : hip::DeviceTransport {
    explicit Mock(std::shared_ptr<mem::MtbUmaMemoryManager> m):memory(std::move(m)) {}
    std::shared_ptr<mem::MtbUmaMemoryManager> memory;
    unsigned attempts=0,releases=0,launches=0;
    std::uint64_t gpu_at_allocate=0,gpu_at_release=0,total_at_launch=0,cpu_at_launch=0;
    bool fail_null=false,fail_partial=false,fail_release=false,fail_download=false;
    int allocate(std::size_t n,void*& p) noexcept override {
        ++attempts; gpu_at_allocate=memory->telemetry().gpu_allocated_bytes;
        if(fail_null) { p=nullptr; return 1; }
        p=new(std::nothrow) std::uint8_t[n];
        if(!p) return 2;
        return fail_partial?3:0;
    }
    int release(void* p) noexcept override {
        ++releases; gpu_at_release=memory->telemetry().gpu_allocated_bytes;
        // Actual test allocation is freed even when fake runtime reports
        // ambiguous failure; ledger must not assume that fact.
        delete[] static_cast<std::uint8_t*>(p);
        return fail_release?4:0;
    }
    int upload(void* d,const void* s,std::size_t n) noexcept override { std::memcpy(d,s,n); return 0; }
    int download(void* d,const void* s,std::size_t n) noexcept override {
        std::memcpy(d,s,n); return fail_download?5:0;
    }
    int execute(const hip::DeviceComputeKernel& k,const void* in,std::size_t n,void* out,std::size_t m) noexcept override {
        ++launches; total_at_launch=memory->telemetry().total_allocated_bytes;
        cpu_at_launch=memory->telemetry().cpu_allocated_bytes;
        try { return k(in,n,out,m,nullptr); } catch(...) { return 6; }
    }
};
hip::ComputeConfig config(const std::shared_ptr<mem::MtbUmaMemoryManager>& m,bool fallback=true) {
    hip::ComputeConfig c{}; c.uma_budget=m; c.allow_cpu_fallback=fallback; return c;
}
void allocation_lifetime() {
    auto m=ledger(64,24); auto mock=std::make_shared<Mock>(m);
    hip::MtbHipComputeProvider p;
    auto cfg=config(m);
    CHECK(p.initialize_simulated(cfg,mock));
    CHECK(p.telemetry().uma_budget_enabled && p.telemetry().gpu_operations==0);
    CHECK(m->track_allocation(15,"existing",mem::UmaDomain::CpuHost,mem::EvictionPriority::Normal,5));
    auto a=p.allocate_buffer(16);
    CHECK(a && mock->attempts==1 && mock->gpu_at_allocate==16 && m->telemetry().total_allocated_bytes==21);
    CHECK(m->allocations().size()==2 && m->allocations().back().priority==mem::EvictionPriority::CriticalPinned);
    CHECK(m->allocations().back().tag=="hip.simulated-device");
    CHECK(err(p.allocate_buffer(9),hip::HipErrorCode::BudgetRejected));
    CHECK(mock->attempts==1 && p.telemetry().budget_rejections==1 && m->telemetry().gpu_allocated_bytes==16);
    auto b=p.allocate_buffer(8);
    CHECK(b && m->telemetry().gpu_allocated_bytes==24);
    const auto retained_id=m->allocations().back().allocation_id;
    const auto retained_serial=m->allocation_serial(retained_id);
    hip::HipBuffer survivor=std::move(b.value());
    a.value()=std::move(survivor);
    CHECK(m->telemetry().gpu_allocated_bytes==8 && mock->gpu_at_release==24);
    CHECK(m->allocation_serial(retained_id)==retained_serial);
    survivor=std::move(a.value());
    p.shutdown();
    CHECK(m->telemetry().gpu_allocated_bytes==8);
    CHECK(p.initialize_simulated(cfg,mock));
    CHECK(err(p.free_buffer(survivor),hip::HipErrorCode::ForeignBuffer));
    survivor=hip::HipBuffer{};
    CHECK(m->telemetry().gpu_allocated_bytes==0 && m->telemetry().total_allocated_bytes==5);
    CHECK(mock->releases==2 && m->allocations().size()==1);
    CHECK(m->release_allocation(15,*m->allocation_serial(15)));
}
void rollback_and_retention() {
    auto m=ledger(64,32); auto mock=std::make_shared<Mock>(m);
    hip::MtbHipComputeProvider p;
    CHECK(p.initialize_simulated(config(m),mock));
    mock->fail_null=true;
    CHECK(err(p.allocate_buffer(8),hip::HipErrorCode::AllocationFailed));
    CHECK(mock->attempts==1 && mock->gpu_at_allocate==8 && m->telemetry().total_allocated_bytes==0);
    mock->fail_null=false; mock->fail_partial=true;
    CHECK(err(p.allocate_buffer(8),hip::HipErrorCode::AllocationFailed));
    CHECK(mock->releases==1 && mock->gpu_at_release==8 && m->telemetry().total_allocated_bytes==0);
    mock->fail_release=true;
    CHECK(err(p.allocate_buffer(8),hip::HipErrorCode::AllocationFailed));
    CHECK(m->telemetry().gpu_allocated_bytes==8 && p.telemetry().allocated_bytes==8 && p.telemetry().release_failures==1);
    mock->fail_partial=false; mock->fail_release=false;
    auto a=p.allocate_buffer(16);
    CHECK(a && m->telemetry().gpu_allocated_bytes==24);
    mock->fail_release=true;
    CHECK(err(p.free_buffer(a.value()),hip::HipErrorCode::HipApiError));
    CHECK(m->telemetry().gpu_allocated_bytes==24 && p.telemetry().allocated_bytes==24);
    p.shutdown();
    CHECK(m->telemetry().gpu_allocated_bytes==24 && m->allocations().size()==2);
    CHECK(!m->plan_eviction_up_to(1));
    CHECK(p.initialize_simulated(config(m),mock));
    CHECK(err(p.allocate_buffer(9),hip::HipErrorCode::BudgetRejected));
    // Test owner knows its simulated transport really freed both buffers.
    // On native failure do not clear records without equivalent proof.
    while(!m->allocations().empty()) {
        const auto a_record=m->allocations().back();
        CHECK(m->release_allocation(a_record.allocation_id,a_record.serial));
    }
    CHECK(m->telemetry().total_allocated_bytes==0);
}
void staged_execution() {
    const std::array<std::uint8_t,4> in{1,2,3,4},sentinel{9,9,9,9},expected{254,253,252,251};
    for(bool fallback:{false,true}) {
        auto m=ledger(16,8); auto mock=std::make_shared<Mock>(m);
        hip::MtbHipComputeProvider p(invert,mock_kernel());
        const auto cfg=config(m,fallback);
        CHECK(p.initialize_simulated(cfg,mock));
        auto out=sentinel;
        CHECK(p.execute_or_fallback(in.data(),in.size(),out.data(),out.size()) && out==expected);
        CHECK(mock->total_at_launch==12 && mock->cpu_at_launch==4 && m->telemetry().total_allocated_bytes==0);
        CHECK(p.telemetry().simulated_operations==1 && p.telemetry().gpu_operations==0);
        mem::UmaPlatformSnapshot s{};
        s.physical_ram_bytes=16; s.os_reserved_floor_bytes=0; s.live_gpu_budget_bytes=4;
        CHECK(m->update_platform_snapshot(s));
        out=sentinel; const auto launches=mock->launches;
        const auto r=p.execute_or_fallback(in.data(),in.size(),out.data(),out.size());
        CHECK(mock->launches==launches && m->telemetry().total_allocated_bytes==0);
        if(fallback) CHECK(r && out==expected && p.telemetry().last_execution_backend==hip::ComputeBackend::CpuFallback);
        else CHECK(err(r,hip::HipErrorCode::BudgetRejected) && out==sentinel);
        s.live_gpu_budget_bytes=8; s.physical_ram_bytes=3;
        CHECK(m->update_platform_snapshot(s));
        const auto attempts=mock->attempts;
        out=sentinel;
        CHECK(err(p.execute_or_fallback(in.data(),in.size(),out.data(),out.size()),hip::HipErrorCode::BudgetRejected));
        CHECK(mock->attempts==attempts && out==sentinel && m->telemetry().total_allocated_bytes==0);
        s.physical_ram_bytes=16;
        CHECK(m->update_platform_snapshot(s));
        mock->fail_download=true;
        out=sentinel;
        const auto d=p.execute_or_fallback(in.data(),in.size(),out.data(),out.size());
        CHECK(m->telemetry().total_allocated_bytes==0);
        if(fallback) CHECK(d && out==expected && p.telemetry().last_execution_backend==hip::ComputeBackend::CpuFallback);
        else CHECK(err(d,hip::HipErrorCode::TransferFailed) && out==sentinel);
    }
}
void cpu_and_stale() {
    auto unknown=std::make_shared<mem::MtbUmaMemoryManager>();
    hip::MtbHipComputeProvider p(invert);
    auto cfg=config(unknown); cfg.prefer_hip=false;
    CHECK(err(p.initialize(cfg),hip::HipErrorCode::InvalidState));
    auto m=ledger(12,0); cfg.uma_budget=m;
    CHECK(p.initialize(cfg));
    auto a=p.allocate_buffer(8);
    CHECK(a && m->telemetry().cpu_allocated_bytes==8 && m->telemetry().gpu_allocated_bytes==0);
    auto b=p.allocate_buffer(5);
    CHECK(err(b,hip::HipErrorCode::BudgetRejected));
    std::array<std::uint8_t,4> in{1,2,3,4},out{};
    CHECK(p.execute_or_fallback(in.data(),4,out.data(),4) && out[0]==254);
    CHECK(m->telemetry().cpu_allocated_bytes==8);
    // Owner violates normal reservation protocol by replacing a live
    // record. A stale token must not release the replacement.
    const auto record=m->allocations().front();
    CHECK(m->release_allocation(record.allocation_id,record.serial));
    CHECK(m->track_allocation(record.allocation_id,"replacement",mem::UmaDomain::CpuHost,
        mem::EvictionPriority::CriticalPinned,4));
    CHECK(err(p.free_buffer(a.value()),hip::HipErrorCode::BudgetReleaseFailed));
    CHECK(m->telemetry().cpu_allocated_bytes==4 && p.telemetry().budget_release_failures==1);
    CHECK(m->release_allocation(record.allocation_id,*m->allocation_serial(record.allocation_id)));
    CHECK(m->track_allocation((std::numeric_limits<std::uint64_t>::max)(),"id-ceiling",mem::UmaDomain::CpuHost,
        mem::EvictionPriority::Normal,1));
    CHECK(err(p.allocate_buffer(1),hip::HipErrorCode::BudgetRejected));
    CHECK(m->allocations().size()==1);
    p.shutdown();
    cfg.uma_budget={};
    CHECK(p.initialize(cfg) && !p.telemetry().uma_budget_enabled);
    CHECK(p.allocate_buffer(64));
    CHECK(m->telemetry().total_allocated_bytes==1);
}
void callback_exception() {
    auto m=ledger(8,0);
    hip::MtbHipComputeProvider p([&](const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t)->bool {
        CHECK(m->telemetry().cpu_allocated_bytes==4);
        throw std::runtime_error("CPU failure");
    });
    auto cfg=config(m); cfg.prefer_hip=false;
    CHECK(p.initialize(cfg));
    std::array<std::uint8_t,4> in{},out{1,1,1,1}; const auto old=out;
    CHECK(err(p.execute_or_fallback(in.data(),4,out.data(),4),hip::HipErrorCode::CallbackFailed));
    CHECK(out==old && m->telemetry().total_allocated_bytes==0);
}
}
int main() {
    allocation_lifetime(); rollback_and_retention(); staged_execution(); cpu_and_stale(); callback_exception();
    std::cout<<"PASS: "<<checks<<" HIP UMA reservation checks (CPU/simulated transport)\n";
}
