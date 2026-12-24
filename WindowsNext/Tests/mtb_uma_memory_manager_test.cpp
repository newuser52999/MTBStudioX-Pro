#include "../Source/Core/mtb_uma_memory_manager.hpp"
#include <cstdlib>
#include <array>
#include <atomic>
#include <thread>
#include <iostream>
#include <limits>
#include <type_traits>

using namespace mtb::memory;
namespace {
constexpr auto G=kBytesPerGiB;
using D=UmaDomain;
using P=EvictionPriority;
using E=UmaErrorCode;
unsigned checks=0;
void require(bool cond,const char* expression,int line) {
    ++checks;
    if (!cond) { std::cerr<<"FAIL line "<<line<<": "<<expression<<'\n'; std::exit(1); }
}
#define CHECK(expr) require(static_cast<bool>(expr),#expr,__LINE__)
template<typename T> bool error_is(const Result<T>& r,E e) { return !r && r.error().code==e; }
void track(MtbUmaMemoryManager& m,std::uint64_t id,D d,P p,std::uint64_t bytes,std::uint64_t tick=0) {
    CHECK(m.track_allocation(id,"resource",d,p,bytes,tick));
}
void release(MtbUmaMemoryManager& m,std::uint64_t id) {
    const auto serial=m.allocation_serial(id);
    CHECK(serial);
    CHECK(m.release_allocation(id,*serial));
}
void budgets() {
    UmaPlatformSnapshot s{};
    s.gpu_dedicated_carveout_bytes=2*G;
    auto b=compute_effective_uma_pool(s);
    CHECK(b.valid && b.physical_estimated && !b.live_gpu_budget);
    CHECK(b.physical_total_bytes==32*G && b.reserved_system_bytes==6*G);
    CHECK(b.effective_app_budget_bytes==26*G && b.effective_gpu_cap_bytes==16*G);
    s.os_available_known=true;
    s.os_available_ram_bytes=18*G;
    s.tracked_app_resident_bytes=8*G;
    b=compute_effective_uma_pool(s);
    CHECK(b.effective_app_budget_bytes==26*G);
    s.tracked_app_resident_bytes=0;
    CHECK(compute_effective_uma_pool(s).effective_app_budget_bytes==18*G);
    s.os_available_ram_bytes=0;
    CHECK(compute_effective_uma_pool(s).effective_app_budget_bytes==0);
    s.os_available_ram_bytes=26*G;
    s.live_gpu_budget_bytes=0;
    b=compute_effective_uma_pool(s);
    CHECK(b.live_gpu_budget && b.effective_gpu_cap_bytes==0);
    s.live_gpu_budget_bytes=99*G;
    CHECK(compute_effective_uma_pool(s).effective_gpu_cap_bytes==26*G);
    s.os_available_ram_bytes=33*G;
    CHECK(!compute_effective_uma_pool(s).valid);
    s.os_available_ram_bytes=30*G;
    s.tracked_app_resident_bytes=3*G;
    CHECK(!compute_effective_uma_pool(s).valid);
    s.tracked_app_resident_bytes=0;
    s.is_unified_memory=false;
    CHECK(!compute_effective_uma_pool(s).valid);
    s.is_unified_memory=true;
    s.physical_ram_bytes=0;
    CHECK(!compute_effective_uma_pool(s).valid);
    const auto host=query_host_uma_snapshot();
    CHECK(!host.is_unified_memory && !host.live_gpu_budget_bytes && host.estimated_gpu_cap_bytes==0);
}
void lifecycle() {
    static_assert(!std::is_copy_constructible_v<MtbUmaMemoryManager>);
    MtbUmaMemoryManager m;
    CHECK(error_is(m.track_allocation(1,"x",D::CpuHost,P::Normal,G),E::InvalidState));
    CHECK(error_is(m.plan_eviction_up_to(G),E::InvalidState));
    CHECK(m.initialize({}));
    track(m,1,D::CpuHost,P::Normal,G);
    track(m,2,D::GpuRender,P::High,2*G);
    track(m,3,D::NpuWeights,P::CriticalPinned,3*G);
    track(m,4,D::MediaCodec,P::LowCache,4*G);
    const auto t=m.telemetry();
    CHECK(t.total_allocated_bytes==10*G && t.active_allocations==4);
    CHECK(t.cpu_allocated_bytes==G && t.gpu_allocated_bytes==2*G &&
          t.npu_allocated_bytes==3*G && t.media_allocated_bytes==4*G);
    CHECK(error_is(m.initialize({}),E::InvalidState));
    CHECK(error_is(m.track_allocation(1,"dup",D::CpuHost,P::Normal,G),E::DuplicateAllocationId));
    CHECK(error_is(m.track_allocation(5,"bad",static_cast<D>(255),P::Normal,G),E::InvalidArgument));
    CHECK(error_is(m.track_allocation(5,"bad",D::CpuHost,static_cast<P>(255),G),E::InvalidArgument));
    CHECK(error_is(m.track_allocation(5,"bad",D::CpuHost,P::Normal,0),E::InvalidArgument));
    CHECK(error_is(m.track_allocation(5,"overflow",D::CpuHost,P::Normal,
                    (std::numeric_limits<std::uint64_t>::max)()),E::ArithmeticOverflow));
    CHECK(error_is(m.confirm_eviction(3,*m.allocation_serial(3)),E::InvalidArgument));
    CHECK(m.telemetry().total_allocated_bytes==10*G && m.telemetry().eviction_count==0);
    const auto old=*m.allocation_serial(1);
    release(m,1);
    track(m,1,D::CpuHost,P::Normal,G);
    CHECK(error_is(m.confirm_eviction(1,old),E::StaleAllocation));
    CHECK(error_is(m.release_allocation(1,old),E::StaleAllocation));
    CHECK(m.telemetry().total_allocated_bytes==10*G);
    UmaPlatformSnapshot invalid{};
    invalid.physical_ram_bytes=0;
    CHECK(error_is(m.update_platform_snapshot(invalid),E::InvalidArgument));
    CHECK(m.budget().effective_app_budget_bytes==26*G);
    release(m,1);release(m,2);release(m,3);release(m,4);
    const auto after=m.telemetry();
    CHECK(after.total_allocated_bytes==0 && after.active_allocations==0 && after.peak_allocated_bytes==10*G);
    CHECK(t.total_allocated_bytes==10*G && t.active_allocations==4); // immutable snapshot
    CHECK(m.initialize({}));
    track(m,1,D::CpuHost,P::Normal,G);
    CHECK(*m.allocation_serial(1)!=old);
}
void eviction() {
    MtbUmaMemoryManager m;
    CHECK(m.initialize({}));
    track(m,10,D::GpuRender,P::CriticalPinned,10*G);
    track(m,11,D::GpuRender,P::LowCache,4*G);
    track(m,12,D::GpuRender,P::Normal,2*G);
    CHECK(error_is(m.track_allocation(13,"new",D::GpuRender,P::High,3*G),E::BudgetExceeded));
    CHECK(m.telemetry().gpu_allocated_bytes==16*G && m.telemetry().eviction_count==0);
    const auto plan=m.plan_eviction_for_allocation(D::GpuRender,P::High,3*G);
    CHECK(plan && plan.value().victims.size()==1 && plan.value().planned_gpu_bytes==4*G);
    const auto& v=plan.value().victims.front();
    CHECK(v.allocation_id==11 && m.telemetry().active_allocations==3);
    CHECK(m.confirm_eviction(v.allocation_id,v.serial));
    track(m,13,D::GpuRender,P::High,3*G);
    CHECK(m.telemetry().gpu_allocated_bytes==15*G && m.telemetry().eviction_count==1);
    CHECK(m.telemetry().evicted_bytes_total==4*G);
    CHECK(error_is(m.plan_eviction_for_allocation(D::GpuRender,P::CriticalPinned,10*G),E::BudgetExceeded));
    CHECK(error_is(m.plan_eviction_for_allocation(D::GpuRender,P::LowCache,2*G),E::BudgetExceeded));
    CHECK(m.telemetry().gpu_allocated_bytes==15*G && m.telemetry().eviction_count==1);
    CHECK(error_is(m.plan_eviction_up_to(G,D::NpuWeights),E::BudgetExceeded));
    const auto empty=m.plan_eviction_up_to(0);
    CHECK(empty && empty.value().victims.empty());
}
void dual_constraints() {
    MtbUmaMemoryManager m;
    CHECK(m.initialize({}));
    track(m,1,D::GpuRender,P::CriticalPinned,8*G);
    track(m,2,D::GpuRender,P::LowCache,6*G,3);
    track(m,3,D::CpuHost,P::LowCache,2*G,2);
    track(m,4,D::CpuHost,P::LowCache,2*G,1);
    track(m,5,D::CpuHost,P::CriticalPinned,8*G);
    const auto plan=m.plan_eviction_for_allocation(D::GpuRender,P::High,8*G);
    CHECK(plan && plan.value().victims.size()==2);
    CHECK(plan.value().victims[0].allocation_id==2 && plan.value().victims[1].allocation_id==4);
    CHECK(plan.value().planned_gpu_bytes==6*G && plan.value().planned_total_bytes==8*G);
    CHECK(m.telemetry().total_allocated_bytes==26*G);
    CHECK(m.touch_allocation(4,4));
    const auto p2=m.plan_eviction_up_to(2*G,D::CpuHost);
    CHECK(p2 && p2.value().victims[0].allocation_id==3);
    for(const auto& v:plan.value().victims) CHECK(m.confirm_eviction(v.allocation_id,v.serial));
    track(m,6,D::GpuRender,P::High,8*G);
    CHECK(m.telemetry().total_allocated_bytes==26*G && m.telemetry().gpu_allocated_bytes==16*G);
}
void pressure() {
    MtbUmaMemoryManager m;
    CHECK(m.initialize({}));
    track(m,1,D::GpuRender,P::Normal,11*G);
    CHECK(m.telemetry().pressure_level==PressureLevel::Normal);
    track(m,2,D::GpuRender,P::Normal,2*G);
    CHECK(m.telemetry().pressure_level==PressureLevel::Elevated);
    CHECK(m.telemetry().gpu_pressure_ratio>m.telemetry().total_pressure_ratio);
    CHECK(m.telemetry().recommended_resolution_scale<1.0f && m.telemetry().recommended_resolution_scale>0.5f);
    release(m,2);
    CHECK(m.telemetry().pressure_level==PressureLevel::Elevated);
    UmaPlatformSnapshot s{};
    s.live_gpu_budget_bytes=8*G;
    CHECK(m.update_platform_snapshot(s));
    CHECK(m.telemetry().pressure_level==PressureLevel::Critical && m.telemetry().gpu_allocated_bytes==11*G);
    CHECK(m.telemetry().recommended_resolution_scale==0.5f && m.telemetry().eviction_count==0);
    release(m,1);
    CHECK(m.telemetry().pressure_level==PressureLevel::Normal);
    s.live_gpu_budget_bytes=0;
    CHECK(m.update_platform_snapshot(s));
    CHECK(error_is(m.track_allocation(3,"gpu",D::GpuRender,P::Normal,G),E::BudgetExceeded));
    s.os_available_known=true;
    s.os_available_ram_bytes=0;
    CHECK(m.update_platform_snapshot(s));
    CHECK(m.telemetry().pressure_level==PressureLevel::Critical && m.available_budget_bytes()==0);
    CHECK(error_is(m.track_allocation(4,"cpu",D::CpuHost,P::Normal,G),E::BudgetExceeded));
    UmaManagerConfig bad{};
    bad.exit_critical_ratio=0.0;
    CHECK(error_is(m.initialize(bad),E::InvalidArgument));
}
void concurrent_admission() {
    MtbUmaMemoryManager m;
    UmaManagerConfig cfg{};
    cfg.platform.physical_ram_bytes=4;
    cfg.platform.os_reserved_floor_bytes=0;
    cfg.platform.estimated_gpu_cap_bytes=2;
    CHECK(m.initialize(cfg));
    constexpr std::size_t n=16;
    std::array<UmaAllocationIdentity,n> tokens{};
    std::array<std::thread,n> workers{};
    std::atomic<bool> start{false};
    for (std::size_t i=0;i<n;++i) {
        workers[i]=std::thread([&,i]{
            while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
            const auto res=m.reserve_allocation("concurrent",D::GpuRender,P::CriticalPinned,1);
            if(res) tokens[i]=res.value();
        });
    }
    start.store(true,std::memory_order_release);
    for(auto& w:workers) w.join();
    const auto snapshot=m.allocations();
    CHECK(snapshot.size()==2 && m.telemetry().gpu_allocated_bytes==2);
    std::size_t accepted=0;
    for(std::size_t i=0;i<n;++i) {
        if(!tokens[i].id) continue;
        ++accepted;
        CHECK(tokens[i].serial!=0);
        for(std::size_t j=i+1;j<n;++j)
            if(tokens[j].id) CHECK(tokens[i].id!=tokens[j].id && tokens[i].serial!=tokens[j].serial);
        CHECK(m.release_allocation(tokens[i].id,tokens[i].serial));
    }
    CHECK(accepted==2 && m.telemetry().total_allocated_bytes==0 && m.allocations().empty());
    CHECK(snapshot.size()==2);
    // Reused automatic ID has a different lifetime serial.
    const auto old=m.reserve_allocation("old",D::CpuHost,P::Normal,1);
    CHECK(old);
    CHECK(m.release_allocation(old.value().id,old.value().serial));
    const auto next=m.reserve_allocation("next",D::CpuHost,P::Normal,1);
    CHECK(next && next.value().id==old.value().id && next.value().serial!=old.value().serial);
    CHECK(error_is(m.release_allocation(old.value().id,old.value().serial),E::StaleAllocation));
    CHECK(m.release_allocation(next.value().id,next.value().serial));

    std::atomic<unsigned> errors{0};
    for(auto& w:workers) w=std::thread([&]{
        for(unsigned k=0;k<200;++k) {
            const auto res=m.reserve_allocation("churn",D::CpuHost,P::CriticalPinned,1);
            const auto tele=m.telemetry();
            if(tele.total_allocated_bytes>4 || tele.active_allocations>4) ++errors;
            if(res && !m.release_allocation(res.value().id,res.value().serial)) ++errors;
            if(!res && res.error().code!=E::BudgetExceeded) ++errors;
        }
    });
    for(auto& w:workers) w.join();
    CHECK(errors.load()==0 && m.telemetry().total_allocated_bytes==0 && m.allocations().empty());
}
}
int main() {
    budgets(); lifecycle(); eviction(); dual_constraints(); pressure(); concurrent_admission();
    std::cout<<"PASS: "<<checks<<" UMA checks\n";
}
