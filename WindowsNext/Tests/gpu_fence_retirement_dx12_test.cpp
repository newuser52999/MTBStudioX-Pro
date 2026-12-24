// Fence-keyed retirement with a real D3D12 fence (WARP, so it runs on CI
// runners without a GPU). The queue is held on a gate fence, so "not yet
// completed" is deterministic: the resource must survive until the gate opens.
// This proves ordering against a real fence only; it says nothing about AMD
// hardware.
#include "../Source/Core/dx12_fence.hpp"
#include "../Source/Core/gpu_fence_retirement.hpp"
#include <cstdio>

using Microsoft::WRL::ComPtr;
namespace mem = mtb::memory;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL step %d: %s\n", code, #c); return code; } } while (0)

int main() {
    mtb::Dx12Device d;
    if (!d.start_warp()) return 77;
    mtb::Dx12Fence fence;
    REQUIRE(fence.start(d), 1);
    ComPtr<ID3D12Fence> gate;
    REQUIRE(SUCCEEDED(d.device()->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(gate.GetAddressOf()))), 2);

    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; desc.Width = 65536; desc.Height = 1;
    desc.DepthOrArraySize = 1; desc.MipLevels = 1; desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> res;
    REQUIRE(SUCCEEDED(d.device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(res.GetAddressOf()))), 3);

    mem::MtbUmaMemoryManager uma;
    REQUIRE(static_cast<bool>(uma.initialize(mem::UmaManagerConfig{})), 4);
    REQUIRE(static_cast<bool>(uma.track_allocation(1, "buffer", mem::UmaDomain::GpuRender,
        mem::EvictionPriority::Normal, desc.Width)), 5);
    const mtb::gpu::UmaTicket ticket{1, uma.allocation_serial(1).value_or(0)};

    // GPU: wait for the gate, then signal v.
    REQUIRE(SUCCEEDED(d.queue()->Wait(gate.Get(), 1)), 6);
    const UINT64 v = fence.signal(d);
    REQUIRE(v != 0, 7);
    mtb::gpu::FenceRetirementQueue<ComPtr<ID3D12Resource>> q;
    REQUIRE(q.note_signalled(v) == mtb::gpu::SignalStatus::Accepted, 8);

    ID3D12Resource* raw = res.Get();
    raw->AddRef(); // our probe reference
    REQUIRE(q.retire(v, res, ticket, &uma) == mtb::gpu::RetireStatus::Accepted, 9);
    REQUIRE(!res, 10);

    auto r = q.collect(fence.completed_value(), &uma);
    const bool held = r.status == mtb::gpu::CollectStatus::Ok && r.released == 0 && q.pending() == 1 &&
                      uma.telemetry().gpu_allocated_bytes == desc.Width;
    // Open the gate before any early return, so the queue never stays blocked.
    const bool opened = SUCCEEDED(gate->Signal(1));
    REQUIRE(opened, 11);
    REQUIRE(held, 12);

    // wait_idle signals one more value; the queue must be told about it first.
    REQUIRE(fence.wait_idle(d), 13);
    REQUIRE(q.collect(fence.completed_value(), &uma).status == mtb::gpu::CollectStatus::CompletedAheadOfSignal, 14);
    REQUIRE(q.pending() == 1, 15);
    REQUIRE(q.note_signalled(fence.last_signalled()) == mtb::gpu::SignalStatus::Accepted, 16);
    r = q.collect(fence.completed_value(), &uma);
    REQUIRE(r.status == mtb::gpu::CollectStatus::Ok && r.released == 1 && r.uma_release_failures == 0, 17);
    REQUIRE(uma.allocations().empty(), 18);
    const ULONG left = raw->Release();
    REQUIRE(left == 0, 19); // the queue's reference was dropped, ours was the last

    const auto all = q.release_all_after_idle(fence.completed_value(), &uma);
    REQUIRE(all && all->released == 0, 20);
    std::printf("gpu_fence_retirement_dx12_test: passed on WARP (fence %llu)\n",
                static_cast<unsigned long long>(fence.last_signalled()));
    return 0;
}
