// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Requires the real reconciled MtbUmaMemoryManager header; no stub ledger.
#include "local_preflight.hpp"
#include "mtb_uma_memory_manager.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::nitrofusion2;
using namespace mtb::memory;
using mtb::ai::Provider;
namespace {
unsigned checks{};
constexpr auto G = kBytesPerGiB;
void check(bool ok, const char* label) {
    ++checks;
    if (!ok) {
        std::cerr << "FAIL: " << label << '\n';
        std::exit(EXIT_FAILURE);
    }
}
void expect(const MtbUmaMemoryManager& m, const LocalRequest& r,
            const LocalProfile& gpu, const LocalProfile& cpu,
            Provider expected, const char* label) {
    const auto before = m.telemetry();
    const auto a = preflight_local(m, r, gpu, cpu);
    check((a ? a->provider : Provider::None) == expected, label);
    if (a) {
        check(a->schedule.step_count == r.steps, "uses existing schedule");
        const auto& p = expected == Provider::LocalGpu ? gpu : cpu;
        check(a->peak_cpu_bytes == p.peak_cpu_bytes &&
              a->peak_gpu_bytes == p.peak_gpu_bytes, "exact peak budget");
    }
    check(m.telemetry().total_allocated_bytes == before.total_allocated_bytes &&
          m.telemetry().active_allocations == before.active_allocations &&
          m.telemetry().eviction_count == before.eviction_count &&
          m.telemetry().peak_allocated_bytes == before.peak_allocated_bytes,
          "read-only ledger");
}
}

int main() {
    MtbUmaMemoryManager m;
    const LocalRequest r{"approved-fixture-bundle", 1024, 1024, 2, true};
    LocalProfile gpu{r, Provider::LocalGpu, true, true, true, 2*G, 8*G};
    LocalProfile cpu{r, Provider::LocalCpu, true, true, true, 12*G, 0};
    expect(m,r,gpu,cpu,Provider::None,"uninitialized");
    check(static_cast<bool>(m.initialize({})), "reference initialization");
    expect(m,r,gpu,cpu,Provider::None,"estimated reference not authorization");
    UmaPlatformSnapshot s{};
    s.physical_estimated = false;
    s.os_available_known = true;
    s.os_available_ram_bytes = 26*G;
    s.live_gpu_budget_bytes = 16*G;
    check(static_cast<bool>(m.update_platform_snapshot(s)), "fixture live snapshot");
    expect(m,r,gpu,cpu,Provider::LocalGpu,"GPU preferred");
    auto g = gpu;
    auto c = cpu;
    g.bundle_verified = false;
    expect(m,r,g,cpu,Provider::LocalCpu,"unverified GPU fallback");
    g = gpu; g.peak_validated = false;
    expect(m,r,g,cpu,Provider::LocalCpu,"unknown peak fallback");
    g = gpu; g.runtime_ready = false;
    expect(m,r,g,cpu,Provider::LocalCpu,"missing runtime fallback");
    g = gpu; g.request.bundle_id = "wrong";
    expect(m,r,g,cpu,Provider::LocalCpu,"bundle mismatch");
    g = gpu; g.request.width = 512;
    expect(m,r,g,cpu,Provider::LocalCpu,"resolution mismatch");
    g = gpu; g.request.steps = 1;
    expect(m,r,g,cpu,Provider::LocalCpu,"step mismatch");
    g = gpu; g.request.dedistill = false;
    expect(m,r,g,cpu,Provider::LocalCpu,"LoRA mismatch");
    g = gpu; g.peak_gpu_bytes = 0;
    expect(m,r,g,cpu,Provider::LocalCpu,"GPU estimate must be positive");
    g = gpu; g.peak_cpu_bytes = 0;
    expect(m,r,g,cpu,Provider::LocalCpu,"CPU output not budgeted");
    g = gpu; g.peak_gpu_bytes = (std::numeric_limits<std::uint64_t>::max)();
    expect(m,r,g,cpu,Provider::LocalCpu,"no peak overflow");
    g = gpu; g.provider = Provider::LocalNpu;
    expect(m,r,g,cpu,Provider::LocalCpu,"NPU not offered");
    g = gpu; g.runtime_ready = false; c.peak_gpu_bytes = 1;
    expect(m,r,g,c,Provider::None,"CPU profile cannot require GPU");
    auto bad = r; bad.bundle_id = {};
    expect(m,bad,gpu,cpu,Provider::None,"no trusted bundle ID");
    bad = r; bad.width = 0;
    expect(m,bad,gpu,cpu,Provider::None,"zero dimension");
    bad = r; bad.height = 16385;
    expect(m,bad,gpu,cpu,Provider::None,"oversize dimension");
    bad = r; bad.steps = 5;
    expect(m,bad,gpu,cpu,Provider::None,"invalid steps");
    bad = r; bad.steps = 1;
    expect(m,bad,gpu,cpu,Provider::None,"1-step needs matching evidence");
    g = gpu; g.request = bad;
    expect(m,bad,g,cpu,Provider::LocalGpu,"validated 1-step profile with adapter");
    const auto one = preflight_local(m,bad,g,cpu);
    check(one.has_value() && one->schedule.steps[0].dedistill_scale == 0.0,
          "1-step adapter has zero scale");
    g = gpu; g.peak_cpu_bytes = 10*G; g.peak_gpu_bytes = 16*G;
    expect(m,r,g,cpu,Provider::LocalGpu,"exact combined and GPU cap");
    g.peak_cpu_bytes += 1;
    expect(m,r,g,cpu,Provider::LocalCpu,"one byte over global cap");
    g = gpu; g.peak_gpu_bytes = 16*G + 1;
    expect(m,r,g,cpu,Provider::LocalCpu,"one byte over GPU cap");
    s.live_gpu_budget_bytes.reset();
    check(static_cast<bool>(m.update_platform_snapshot(s)), "unknown GPU allowance");
    expect(m,r,gpu,cpu,Provider::LocalCpu,"unknown GPU fallback");
    s.live_gpu_budget_bytes = 0;
    check(static_cast<bool>(m.update_platform_snapshot(s)), "zero GPU allowance");
    expect(m,r,gpu,cpu,Provider::LocalCpu,"zero GPU fallback");
    s.live_gpu_budget_bytes = 16*G;
    check(static_cast<bool>(m.update_platform_snapshot(s)), "restore allowance");
    check(static_cast<bool>(m.track_allocation(1,"render",UmaDomain::GpuRender,
          EvictionPriority::CriticalPinned,9*G)), "existing graphics usage");
    expect(m,r,gpu,cpu,Provider::LocalCpu,"GPU cap exhausted");
    check(static_cast<bool>(m.track_allocation(2,"host",UmaDomain::CpuHost,
          EvictionPriority::CriticalPinned,6*G)), "existing host usage");
    expect(m,r,gpu,cpu,Provider::None,"combined global limit");
    const auto old = m.allocation_serial(1);
    check(old.has_value() && static_cast<bool>(m.release_allocation(1,*old)),
          "owner release");
    expect(m,r,gpu,cpu,Provider::LocalGpu,"recovered headroom");
    s.os_available_ram_bytes = 7*G; s.tracked_app_resident_bytes = 0;
    check(static_cast<bool>(m.update_platform_snapshot(s)), "OS pressure update");
    expect(m,r,gpu,cpu,Provider::None,"live global pressure");
    std::cout << "PASS: " << checks << " local preflight checks\n";
}
