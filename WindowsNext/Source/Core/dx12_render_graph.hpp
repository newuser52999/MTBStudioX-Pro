#pragma once
// MTB LSR render graph on Direct3D 12 (version 2): placed transient textures
// and buffers, barriers, graphics/compute submission, several frames in flight,
// bounded fence waits, persistent import states, GPU timestamps and UMA ledger
// accounting. Original code.
//
// Threading: one thread owns the graph.
// Synchronisation: the CPU waits only when all frame slots are busy. On the GPU
// each queue first waits for the other queue's previous frame, so transient
// memory shared between frames is never used by two frames at once.
// Caller contract
// - Callbacks record only; per-frame CPU data is indexed with frame_slot().
// - Imported resources outlive every frame that uses them (wait_idle() first).
// - Buffers must be in COMMON when imported (D3D12 decays them to COMMON).
// - A render-target or depth transient must be written first as RenderTarget,
//   DepthWrite or CopyDest, and that first write must cover the whole texture.
// - No multisampling, no subresource states, no copy queue.
#include "lsr_render_graph.hpp"
#include "mtb_uma_memory_manager.hpp"
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <functional>
#include <memory>

namespace mtb::lsr {

inline D3D12_RESOURCE_STATES dx12_state(RgState s) {
 switch (s) {
  case RgState::ShaderRead: return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  case RgState::CopySource: return D3D12_RESOURCE_STATE_COPY_SOURCE;
  case RgState::CopyDest: return D3D12_RESOURCE_STATE_COPY_DEST;
  case RgState::UnorderedAccess: return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
  case RgState::PixelRead: return D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
  case RgState::RenderTarget: return D3D12_RESOURCE_STATE_RENDER_TARGET;
  case RgState::DepthRead: return D3D12_RESOURCE_STATE_DEPTH_READ;
  case RgState::DepthWrite: return D3D12_RESOURCE_STATE_DEPTH_WRITE;
  case RgState::Common:
  case RgState::Present: break;
 }
 return D3D12_RESOURCE_STATE_COMMON;   // PRESENT has the same value
}

enum class RgStatus : std::uint8_t {
 Ok,
 Timeout,      // a frame slot is still busy; nothing was recorded, retry later
 DeviceLost,   // destroy the graph and the device, then rebuild both
 Error         // see error()
};

struct Dx12GraphOptions {
 unsigned frames_in_flight = 2;                  // 1..8
 DWORD wait_ms = 5000;                           // upper bound of every CPU wait
 bool timestamps = true;
 memory::MtbUmaMemoryManager* ledger = nullptr;  // optional; outlives the graph
 std::uint64_t ledger_first_id = 0x5247000000000000ull;
};

struct RgPassTiming {
 std::uint32_t pass = 0;
 RgQueue queue = RgQueue::Graphics;
 double milliseconds = 0;
};

class Dx12RenderGraph {
 template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;
public:
 using Record = std::function<void(ID3D12GraphicsCommandList*)>;

 Dx12RenderGraph() : gpu_(std::make_unique<Gpu>()) {}
 Dx12RenderGraph(const Dx12RenderGraph&) = delete;
 Dx12RenderGraph& operator=(const Dx12RenderGraph&) = delete;
 ~Dx12RenderGraph() {
  // A GPU that is stuck but not removed may still use these objects, so they
  // are deliberately leaked instead of released under it.
  if (gpu_->device && wait_idle() == RgStatus::Timeout) { static_cast<void>(gpu_.release()); return; }
  release_ledger();
 }

 // Declare everything first, then prepare() once, then execute() per frame.
 std::uint32_t import_texture(std::string name, ID3D12Resource* texture, RgState initial, bool persistent = false) {
  return declare_import(std::move(name), texture, initial, persistent);
 }
 std::uint32_t import_buffer(std::string name, ID3D12Resource* buffer) {
  return declare_import(std::move(name), buffer, RgState::Common, false);
 }
 std::uint32_t create_texture(std::string name, const D3D12_RESOURCE_DESC& desc) {
  return declare_transient(std::move(name), desc);
 }
 std::uint32_t create_buffer(std::string name, UINT64 bytes, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {
  D3D12_RESOURCE_DESC d{};
  d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
  d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = flags;
  return declare_transient(std::move(name), d);
 }
 void add_pass(RgPass pass, Record record) {
  passes_.push_back(std::move(pass));
  records_.push_back(std::move(record));
 }

 bool prepare(ID3D12Device* device, const Dx12GraphOptions& options = {}) {
  if (prepared_ || gpu_->device || !device) return fail("already prepared or no device");
  if (options.frames_in_flight < 1 || options.frames_in_flight > 8) return fail("frames_in_flight must be 1..8");
  options_ = options;
  for (std::size_t r = 0; r < resources_.size(); ++r) {
   const auto& d = descs_[r];
   if (d.Dimension == D3D12_RESOURCE_DIMENSION_UNKNOWN) return fail(resources_[r].name + ": no resource");
   if (d.SampleDesc.Count != 1) return fail(resources_[r].name + ": multisampling is not supported");
   if (resources_[r].imported) continue;
   const auto info = device->GetResourceAllocationInfo(0, 1, &d);
   if (info.SizeInBytes == UINT64_MAX || !info.SizeInBytes) return fail(resources_[r].name + ": invalid description");
   resources_[r].bytes = info.SizeInBytes;
  }
  for (const auto& p : passes_)
   for (const auto& a : p.accesses) {
    if (a.resource >= resources_.size()) return fail(p.name + ": unknown resource");
    const auto flags = descs_[a.resource].Flags;
    const bool bad =
     (a.state == RgState::RenderTarget && !(flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) ||
     ((a.state == RgState::DepthRead || a.state == RgState::DepthWrite) &&
      !(flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL)) ||
     (a.state == RgState::UnorderedAccess && !(flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) ||
     (a.state == RgState::Present && resources_[a.resource].decays);
    if (bad) return fail(p.name + ": resource cannot be used in this state");
   }
  plan_ = rg_compile(resources_, passes_);
  if (!plan_.ok) return fail(plan_.error);
  gpu_->device = device;
  if (!create_memory(device) || !create_frames(device)) return false;

  // Render-target and depth transients must be initialised on each activation.
  discards_.assign(plan_.steps.size(), {});
  std::vector<char> seen(resources_.size(), 0);
  for (std::size_t s = 0; s < plan_.steps.size(); ++s)
   for (const auto& a : passes_[plan_.steps[s].pass].accesses) {
    if (seen[a.resource]++ || resources_[a.resource].imported || !target(descs_[a.resource])) continue;
    if (a.state == RgState::RenderTarget || a.state == RgState::DepthWrite)
     discards_[s].push_back(a.resource);
    else if (a.state != RgState::CopyDest)
     return fail(resources_[a.resource].name + ": first use must initialise the texture");
   }
  prepared_ = true;
  return true;
 }

 // Records and submits one frame. Returns without waiting for the GPU to finish it.
 RgStatus execute(ID3D12CommandQueue* graphics, ID3D12CommandQueue* compute) {
  if (lost_) return RgStatus::DeviceLost;
  if (!prepared_) return error_status("not prepared");
  if (FAILED(gpu_->device->GetDeviceRemovedReason())) return lose("device removed");
  ID3D12CommandQueue* queues[2] = {graphics, compute};
  for (const auto& step : plan_.steps) {
   const auto q = static_cast<int>(step.queue);
   if (!queues[q] || queues[q]->GetDesc().Type != list_type(step.queue)) return error_status("wrong or missing queue");
  }
  const unsigned slot = static_cast<unsigned>(frame_ % options_.frames_in_flight);
  Frame& frame = gpu_->frames[slot];
  for (int q = 0; q < 2; ++q) {
   const auto status = wait_fence(q, frame.values[q]);
   if (status != RgStatus::Ok) return status;
  }
  if (frame.pending) { read_timings(frame); frame.pending = false; }
  if (stale_) {   // a persistent import changed state: recompute barriers
   RgPlan next = rg_compile(resources_, passes_);
   if (!next.ok) return error_status(next.error);
   plan_ = std::move(next);
   stale_ = false;
  }

  // Record everything before submitting, so a recording failure submits nothing.
  slot_ = slot;
  for (std::size_t s = 0; s < plan_.steps.size(); ++s) {
   const auto& step = plan_.steps[s];
   auto* list = frame.lists[s].Get();
   if (FAILED(frame.allocators[s]->Reset()) || FAILED(list->Reset(frame.allocators[s].Get(), nullptr)))
    return error_status("command list reset failed");
   const UINT query = static_cast<UINT>(s) * 2;
   if (frame.queries) list->EndQuery(frame.queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, query);
   barriers(list, step.pre);
   for (auto r : discards_[s]) list->DiscardResource(gpu_->resources[r].Get(), nullptr);
   if (records_[step.pass]) records_[step.pass](list);
   barriers(list, step.post);
   if (frame.queries) {
    list->EndQuery(frame.queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, query + 1);
    list->ResolveQueryData(frame.queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, query, 2, frame.readback.Get(),
                           query * sizeof(UINT64));
   }
   if (FAILED(list->Close())) return error_status(passes_[step.pass].name + ": recording failed");
  }

  const UINT64 previous[2] = {values_[0], values_[1]};
  for (int q = 0; q < 2; ++q)
   if (queues[q] && previous[1 - q] && FAILED(queues[q]->Wait(gpu_->fences[1 - q].Get(), previous[1 - q])))
    return lose("queue wait failed");
  std::vector<UINT64> signalled(plan_.steps.size(), 0);
  for (std::size_t s = 0; s < plan_.steps.size(); ++s) {
   const auto& step = plan_.steps[s];
   const auto q = static_cast<int>(step.queue);
   for (auto w : step.waits)
    if (FAILED(queues[q]->Wait(gpu_->fences[1 - q].Get(), signalled[w]))) return lose("queue wait failed");
   ID3D12CommandList* submit[] = {frame.lists[s].Get()};
   queues[q]->ExecuteCommandLists(1, submit);
   signalled[s] = ++values_[q];
   if (FAILED(queues[q]->Signal(gpu_->fences[q].Get(), signalled[s]))) return lose("queue signal failed");
  }
  for (int q = 0; q < 2; ++q) {
   frame.values[q] = values_[q];
   if (queues[q]) queues[q]->GetTimestampFrequency(&frequency_[q]);
  }
  frame.pending = frame.queries != nullptr;
  for (std::size_t r = 0; r < resources_.size(); ++r)
   if (resources_[r].persistent && resources_[r].initial != plan_.final_states[r]) {
    resources_[r].initial = plan_.final_states[r];
    stale_ = true;
   }
  ++frame_;
  if (FAILED(gpu_->device->GetDeviceRemovedReason())) return lose("device removed");
  return RgStatus::Ok;
 }

 // Bounded wait for every submitted frame; also collects the newest timings.
 RgStatus wait_idle() {
  if (lost_) return RgStatus::DeviceLost;
  if (!prepared_) return RgStatus::Ok;
  for (int q = 0; q < 2; ++q) {
   const auto status = wait_fence(q, values_[q]);
   if (status != RgStatus::Ok) return status;
  }
  for (std::uint64_t i = 0; i < options_.frames_in_flight; ++i) {   // oldest first
   Frame& frame = gpu_->frames[static_cast<std::size_t>((frame_ + i) % options_.frames_in_flight)];
   if (frame.pending) { read_timings(frame); frame.pending = false; }
  }
  return RgStatus::Ok;
 }

 // Swaps an imported resource (for example the current back buffer).
 bool set_import(std::uint32_t id, ID3D12Resource* resource) {
  if (id >= resources_.size() || !resources_[id].imported || resources_[id].persistent || !resource)
   return fail("only a non-persistent import can be swapped");
  const auto d = resource->GetDesc();
  const auto& old = descs_[id];
  if (d.Dimension != old.Dimension || d.Width != old.Width || d.Height != old.Height || d.Format != old.Format ||
      d.Flags != old.Flags)
   return fail("swapped resource differs from the declared one");
  gpu_->resources[id] = resource;
  return true;
 }

 [[nodiscard]] ID3D12Resource* resource(std::uint32_t id) const {
  return id < gpu_->resources.size() ? gpu_->resources[id].Get() : nullptr;
 }
 [[nodiscard]] ID3D12Resource* texture(std::uint32_t id) const { return resource(id); }
 [[nodiscard]] unsigned frame_slot() const { return slot_; }
 [[nodiscard]] std::uint64_t frames_submitted() const { return frame_; }
 [[nodiscard]] const std::vector<RgPassTiming>& timings() const { return timings_; }
 [[nodiscard]] std::uint64_t transient_bytes() const {
  std::uint64_t total = 0;
  for (auto b : plan_.block_bytes) total += b;
  return total;
 }
 [[nodiscard]] const RgPlan& plan() const { return plan_; }
 [[nodiscard]] const std::string& error() const { return error_; }

private:
 struct Frame {
  std::vector<Ptr<ID3D12CommandAllocator>> allocators;
  std::vector<Ptr<ID3D12GraphicsCommandList>> lists;
  Ptr<ID3D12QueryHeap> queries;
  Ptr<ID3D12Resource> readback;
  UINT64 values[2] = {0, 0};
  bool pending = false;
 };
 struct Gpu {   // destroyed bottom-up: frames and resources before their heaps
  Ptr<ID3D12Device> device;
  std::vector<Ptr<ID3D12Heap>> heaps;
  std::vector<Ptr<ID3D12Resource>> resources;
  Ptr<ID3D12Fence> fences[2];
  std::vector<Frame> frames;
  HANDLE event = nullptr;
  ~Gpu() { if (event) CloseHandle(event); }
 };

 static bool target(const D3D12_RESOURCE_DESC& d) {
  return (d.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL)) != 0;
 }
 static D3D12_COMMAND_LIST_TYPE list_type(RgQueue q) {
  return q == RgQueue::Compute ? D3D12_COMMAND_LIST_TYPE_COMPUTE : D3D12_COMMAND_LIST_TYPE_DIRECT;
 }
 std::uint32_t declare_import(std::string name, ID3D12Resource* resource, RgState initial, bool persistent) {
  const auto desc = resource ? resource->GetDesc() : D3D12_RESOURCE_DESC{};
  const bool buffer = desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER;
  resources_.push_back({std::move(name), 0, true, buffer ? RgState::Common : initial, 0, persistent, buffer});
  descs_.push_back(desc);
  gpu_->resources.emplace_back(resource);
  return static_cast<std::uint32_t>(resources_.size() - 1);
 }
 std::uint32_t declare_transient(std::string name, const D3D12_RESOURCE_DESC& desc) {
  const bool buffer = desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER;
  const std::uint8_t heap_class = buffer ? 2 : target(desc) ? 1 : 0;
  resources_.push_back({std::move(name), 0, false, RgState::Common, heap_class, false, buffer});
  descs_.push_back(desc);
  gpu_->resources.emplace_back();
  return static_cast<std::uint32_t>(resources_.size() - 1);
 }
 bool create_memory(ID3D12Device* device) {
  gpu_->heaps.resize(plan_.block_bytes.size());
  for (const auto& place : plan_.placements) {
   const auto r = place.resource;
   auto& heap = gpu_->heaps[place.block];
   if (!heap) {
    D3D12_HEAP_DESC h{};
    h.SizeInBytes = plan_.block_bytes[place.block];
    h.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    const D3D12_HEAP_FLAGS flags[] = {D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES,
                                      D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES, D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS};
    h.Flags = flags[resources_[r].heap_class];
    if (options_.ledger) {
     const auto id = options_.ledger_first_id + place.block;
     const auto tracked = options_.ledger->track_allocation(id, "render graph heap", memory::UmaDomain::GpuRender,
                                                            memory::EvictionPriority::High, h.SizeInBytes);
     if (!tracked) return fail("UMA budget: " + tracked.error().message);
     ledger_ids_.push_back({id, *options_.ledger->allocation_serial(id)});
    }
    if (FAILED(device->CreateHeap(&h, IID_PPV_ARGS(&heap)))) return fail("heap creation failed");
   }
   if (FAILED(device->CreatePlacedResource(heap.Get(), 0, &descs_[r], D3D12_RESOURCE_STATE_COMMON, nullptr,
                                           IID_PPV_ARGS(&gpu_->resources[r]))))
    return fail(resources_[r].name + ": placed resource creation failed");
  }
  return true;
 }
 bool create_frames(ID3D12Device* device) {
  for (auto& fence : gpu_->fences)
   if (FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) return fail("fence creation failed");
  gpu_->event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  if (!gpu_->event) return fail("event creation failed");
  const std::size_t n = plan_.steps.size();
  gpu_->frames.resize(options_.frames_in_flight);
  for (auto& frame : gpu_->frames) {
   frame.allocators.resize(n);
   frame.lists.resize(n);
   for (std::size_t s = 0; s < n; ++s) {
    const auto type = list_type(plan_.steps[s].queue);
    if (FAILED(device->CreateCommandAllocator(type, IID_PPV_ARGS(&frame.allocators[s]))) ||
        FAILED(device->CreateCommandList(0, type, frame.allocators[s].Get(), nullptr, IID_PPV_ARGS(&frame.lists[s]))) ||
        FAILED(frame.lists[s]->Close()))
     return fail("command list creation failed");
   }
   if (!options_.timestamps || !n) continue;
   D3D12_QUERY_HEAP_DESC q{};
   q.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
   q.Count = static_cast<UINT>(n * 2);
   D3D12_HEAP_PROPERTIES heap{};
   heap.Type = D3D12_HEAP_TYPE_READBACK;
   D3D12_RESOURCE_DESC b{};
   b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   b.Width = n * 2 * sizeof(UINT64); b.Height = 1; b.DepthOrArraySize = 1; b.MipLevels = 1;
   b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(device->CreateQueryHeap(&q, IID_PPV_ARGS(&frame.queries))) ||
       FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                              IID_PPV_ARGS(&frame.readback))))
    return fail("timestamp resources failed");
  }
  return true;
 }
 RgStatus wait_fence(int q, UINT64 value) {
  auto* fence = gpu_->fences[q].Get();
  auto done = fence->GetCompletedValue();
  if (done == UINT64_MAX) return lose("device removed");
  if (done >= value) return RgStatus::Ok;
  ResetEvent(gpu_->event);
  if (FAILED(fence->SetEventOnCompletion(value, gpu_->event))) return lose("fence wait failed");
  const DWORD result = WaitForSingleObject(gpu_->event, options_.wait_ms);
  done = fence->GetCompletedValue();
  if (done == UINT64_MAX || FAILED(gpu_->device->GetDeviceRemovedReason())) return lose("device removed");
  if (done >= value) return RgStatus::Ok;
  if (result == WAIT_TIMEOUT) { error_ = "GPU did not finish in time"; return RgStatus::Timeout; }
  // A stale signal from an earlier timed-out wait: report busy, the caller retries.
  error_ = "fence not complete"; return RgStatus::Timeout;
 }
 void read_timings(Frame& frame) {
  UINT64* ticks = nullptr;
  const D3D12_RANGE read{0, plan_.steps.size() * 2 * sizeof(UINT64)}, none{0, 0};
  if (FAILED(frame.readback->Map(0, &read, reinterpret_cast<void**>(&ticks)))) return;
  timings_.clear();
  for (std::size_t s = 0; s < plan_.steps.size(); ++s) {
   const auto q = static_cast<int>(plan_.steps[s].queue);
   const UINT64 a = ticks[s * 2], b = ticks[s * 2 + 1];
   const double ms = frequency_[q] && b >= a ? 1000.0 * static_cast<double>(b - a) / static_cast<double>(frequency_[q]) : 0;
   timings_.push_back({plan_.steps[s].pass, plan_.steps[s].queue, ms});
  }
  frame.readback->Unmap(0, &none);
 }
 void barriers(ID3D12GraphicsCommandList* list, const std::vector<RgBarrier>& source) const {
  std::vector<D3D12_RESOURCE_BARRIER> out;
  for (const auto& b : source) {
   D3D12_RESOURCE_BARRIER d{};
   auto* resource = gpu_->resources[b.resource].Get();
   if (b.kind == RgBarrierKind::Alias) {
    d.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
    d.Aliasing.pResourceAfter = resource;
   } else if (b.kind == RgBarrierKind::Uav) {
    d.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    d.UAV.pResource = resource;
   } else {
    if (dx12_state(b.before) == dx12_state(b.after)) continue;   // e.g. Common <-> Present
    d.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    d.Transition.pResource = resource;
    d.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    d.Transition.StateBefore = dx12_state(b.before);
    d.Transition.StateAfter = dx12_state(b.after);
   }
   out.push_back(d);
  }
  if (!out.empty()) list->ResourceBarrier(static_cast<UINT>(out.size()), out.data());
 }
 void release_ledger() {
  if (options_.ledger)
   for (const auto& id : ledger_ids_) static_cast<void>(options_.ledger->release_allocation(id.first, id.second));
  ledger_ids_.clear();
 }
 bool fail(std::string why) { error_ = std::move(why); return false; }
 RgStatus error_status(std::string why) { error_ = std::move(why); return RgStatus::Error; }
 RgStatus lose(const char* why) { lost_ = true; error_ = why; return RgStatus::DeviceLost; }

 std::vector<RgResource> resources_;
 std::vector<D3D12_RESOURCE_DESC> descs_;
 std::vector<RgPass> passes_;
 std::vector<Record> records_;
 RgPlan plan_;
 std::unique_ptr<Gpu> gpu_;
 Dx12GraphOptions options_;
 std::vector<std::vector<std::uint32_t>> discards_;
 std::vector<std::pair<std::uint64_t, std::uint64_t>> ledger_ids_;
 std::vector<RgPassTiming> timings_;
 UINT64 values_[2] = {0, 0}, frequency_[2] = {0, 0};
 std::uint64_t frame_ = 0;
 unsigned slot_ = 0;
 bool prepared_ = false, lost_ = false, stale_ = false;
 std::string error_;
};

}  // namespace mtb::lsr
