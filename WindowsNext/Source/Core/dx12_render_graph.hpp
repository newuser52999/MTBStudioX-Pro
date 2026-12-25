#pragma once
// MTB LSR render graph on Direct3D 12: placed transient textures, barriers,
// graphics/compute submission and fence waits from an RgPlan. Original code.
//
// Limits (version 1)
// - Textures only. Buffers decay to COMMON after every submission, which the
//   plan does not model yet, so they are refused.
// - No multisampling. execute() waits on the CPU until the frame has finished,
//   so frames do not overlap.
// - A render-target or depth transient must be written first as RenderTarget,
//   DepthWrite or CopyDest, and that first write must cover the whole texture.
#include "lsr_render_graph.hpp"
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <functional>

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

class Dx12RenderGraph {
 template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;
public:
 using Record = std::function<void(ID3D12GraphicsCommandList*)>;

 // Declare everything first, then prepare() once, then execute() per frame.
 std::uint32_t import_texture(std::string name, ID3D12Resource* texture, RgState initial) {
  resources_.push_back({std::move(name), 0, true, initial, 0});
  textures_.emplace_back(texture);
  descs_.push_back(texture ? texture->GetDesc() : D3D12_RESOURCE_DESC{});
  return static_cast<std::uint32_t>(resources_.size() - 1);
 }
 std::uint32_t create_texture(std::string name, const D3D12_RESOURCE_DESC& desc) {
  resources_.push_back({std::move(name), 0, false, RgState::Common, static_cast<std::uint8_t>(target(desc) ? 1 : 0)});
  textures_.emplace_back();
  descs_.push_back(desc);
  return static_cast<std::uint32_t>(resources_.size() - 1);
 }
 void add_pass(RgPass pass, Record record) {
  passes_.push_back(std::move(pass));
  records_.push_back(std::move(record));
 }

 bool prepare(ID3D12Device* device) {
  if (prepared_ || !device) return fail("already prepared or no device");
  for (std::size_t r = 0; r < resources_.size(); ++r) {
   const auto& d = descs_[r];
   if (d.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER || d.Dimension == D3D12_RESOURCE_DIMENSION_UNKNOWN)
    return fail(resources_[r].name + ": only textures are supported");
   if (d.SampleDesc.Count != 1) return fail(resources_[r].name + ": multisampling is not supported");
   if (resources_[r].imported) continue;
   const auto info = device->GetResourceAllocationInfo(0, 1, &d);
   if (info.SizeInBytes == UINT64_MAX) return fail(resources_[r].name + ": invalid description");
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
     (a.state == RgState::UnorderedAccess && !(flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS));
    if (bad) return fail(p.name + ": texture lacks the flag for this state");
   }
  plan_ = rg_compile(resources_, passes_);
  if (!plan_.ok) return fail(plan_.error);

  heaps_.resize(plan_.block_bytes.size());
  for (const auto& place : plan_.placements) {
   const auto r = place.resource;
   auto& heap = heaps_[place.block];
   if (!heap) {
    D3D12_HEAP_DESC h{};
    h.SizeInBytes = plan_.block_bytes[place.block];
    h.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    h.Flags = resources_[r].heap_class ? D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES
                                       : D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
    if (FAILED(device->CreateHeap(&h, IID_PPV_ARGS(&heap)))) return fail("heap creation failed");
   }
   if (FAILED(device->CreatePlacedResource(heap.Get(), 0, &descs_[r], D3D12_RESOURCE_STATE_COMMON, nullptr,
                                           IID_PPV_ARGS(&textures_[r]))))
    return fail(resources_[r].name + ": placed resource creation failed");
  }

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

  for (int q = 0; q < 2; ++q)
   if (FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fences_[q]))))
    return fail("fence creation failed");
  allocators_.resize(plan_.steps.size());
  lists_.resize(plan_.steps.size());
  for (std::size_t s = 0; s < plan_.steps.size(); ++s) {
   const auto type = list_type(plan_.steps[s].queue);
   if (FAILED(device->CreateCommandAllocator(type, IID_PPV_ARGS(&allocators_[s]))) ||
       FAILED(device->CreateCommandList(0, type, allocators_[s].Get(), nullptr, IID_PPV_ARGS(&lists_[s]))) ||
       FAILED(lists_[s]->Close()))
    return fail("command list creation failed");
  }
  device_ = device;
  prepared_ = true;
  return true;
 }

 // Records every live pass, submits it and waits for the frame to finish.
 bool execute(ID3D12CommandQueue* graphics, ID3D12CommandQueue* compute) {
  if (!prepared_) return fail("not prepared");
  ID3D12CommandQueue* queues[2] = {graphics, compute};
  for (const auto& step : plan_.steps) {
   const auto q = static_cast<int>(step.queue);
   if (!queues[q] || queues[q]->GetDesc().Type != list_type(step.queue)) return fail("wrong or missing queue");
  }
  // Record everything before submitting, so a recording failure submits nothing.
  for (std::size_t s = 0; s < plan_.steps.size(); ++s) {
   const auto& step = plan_.steps[s];
   auto* list = lists_[s].Get();
   if (FAILED(allocators_[s]->Reset()) || FAILED(list->Reset(allocators_[s].Get(), nullptr)))
    return fail("command list reset failed");
   barriers(list, step.pre);
   for (auto r : discards_[s]) list->DiscardResource(textures_[r].Get(), nullptr);
   if (records_[step.pass]) records_[step.pass](list);
   barriers(list, step.post);
   if (FAILED(list->Close())) return fail(passes_[step.pass].name + ": recording failed");
  }
  std::vector<UINT64> signalled(plan_.steps.size(), 0);
  for (std::size_t s = 0; s < plan_.steps.size(); ++s) {
   const auto& step = plan_.steps[s];
   const auto q = static_cast<int>(step.queue);
   for (auto w : step.waits)
    if (FAILED(queues[q]->Wait(fences_[1 - q].Get(), signalled[w]))) return broken("queue wait failed");
   ID3D12CommandList* submit[] = {lists_[s].Get()};
   queues[q]->ExecuteCommandLists(1, submit);
   signalled[s] = ++values_[q];
   if (FAILED(queues[q]->Signal(fences_[q].Get(), signalled[s]))) return broken("queue signal failed");
  }
  for (int q = 0; q < 2; ++q)   // a null event makes this call block until done
   if (fences_[q]->GetCompletedValue() < values_[q] &&
       FAILED(fences_[q]->SetEventOnCompletion(values_[q], nullptr)))
    return broken("fence wait failed");
  if (FAILED(device_->GetDeviceRemovedReason())) return broken("device removed");
  return true;
 }

 [[nodiscard]] ID3D12Resource* texture(std::uint32_t id) const {
  return id < textures_.size() ? textures_[id].Get() : nullptr;
 }
 [[nodiscard]] const RgPlan& plan() const { return plan_; }
 [[nodiscard]] const std::string& error() const { return error_; }

private:
 static bool target(const D3D12_RESOURCE_DESC& d) {
  return (d.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL)) != 0;
 }
 static D3D12_COMMAND_LIST_TYPE list_type(RgQueue q) {
  return q == RgQueue::Compute ? D3D12_COMMAND_LIST_TYPE_COMPUTE : D3D12_COMMAND_LIST_TYPE_DIRECT;
 }
 void barriers(ID3D12GraphicsCommandList* list, const std::vector<RgBarrier>& source) const {
  std::vector<D3D12_RESOURCE_BARRIER> out;
  for (const auto& b : source) {
   D3D12_RESOURCE_BARRIER d{};
   auto* texture = textures_[b.resource].Get();
   if (b.kind == RgBarrierKind::Alias) {
    d.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
    d.Aliasing.pResourceAfter = texture;
   } else if (b.kind == RgBarrierKind::Uav) {
    d.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    d.UAV.pResource = texture;
   } else {
    if (dx12_state(b.before) == dx12_state(b.after)) continue;   // e.g. Common <-> Present
    d.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    d.Transition.pResource = texture;
    d.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    d.Transition.StateBefore = dx12_state(b.before);
    d.Transition.StateAfter = dx12_state(b.after);
   }
   out.push_back(d);
  }
  if (!out.empty()) list->ResourceBarrier(static_cast<UINT>(out.size()), out.data());
 }
 bool fail(std::string why) { error_ = std::move(why); return false; }
 // After a partial submission the recorded states can no longer be trusted.
 bool broken(const char* why) { prepared_ = false; return fail(why); }

 std::vector<RgResource> resources_;
 std::vector<D3D12_RESOURCE_DESC> descs_;
 std::vector<RgPass> passes_;
 std::vector<Record> records_;
 RgPlan plan_;
 Ptr<ID3D12Device> device_;
 std::vector<Ptr<ID3D12Heap>> heaps_;
 std::vector<Ptr<ID3D12Resource>> textures_;   // declared after heaps_: released first
 std::vector<Ptr<ID3D12CommandAllocator>> allocators_;
 std::vector<Ptr<ID3D12GraphicsCommandList>> lists_;
 std::vector<std::vector<std::uint32_t>> discards_;
 Ptr<ID3D12Fence> fences_[2];
 UINT64 values_[2] = {0, 0};
 bool prepared_ = false;
 std::string error_;
};

}  // namespace mtb::lsr
