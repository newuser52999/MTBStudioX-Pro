// Runs the render graph on real D3D12 direct and compute queues (WARP):
// pixels must survive a graphics -> compute -> graphics chain and memory
// aliasing over several frames, with no debug-layer errors. Exit 77 = no WARP.
#include "../Source/Core/dx12_render_graph.hpp"
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cstring>
#include <memory>

using namespace mtb::lsr;
using Microsoft::WRL::ComPtr;
using S = RgState;
using Q = RgQueue;

namespace {
constexpr UINT kSize = 64;

D3D12_RESOURCE_DESC texture_desc(DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags) {
 D3D12_RESOURCE_DESC d{};
 d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 d.Width = kSize; d.Height = kSize; d.DepthOrArraySize = 1; d.MipLevels = 1;
 d.Format = format; d.SampleDesc.Count = 1; d.Flags = flags;
 return d;
}

// First pixel and whether every pixel matches it; the texture is in COMMON.
bool read_back(ID3D12Device* device, ID3D12CommandQueue* queue, ID3D12Resource* texture, UINT32& pixel) {
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type = D3D12_HEAP_TYPE_READBACK;
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
 UINT64 total = 0;
 const auto desc = texture->GetDesc();
 device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &total);
 D3D12_RESOURCE_DESC b{};
 b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
 b.Width = total; b.Height = 1; b.DepthOrArraySize = 1; b.MipLevels = 1;
 b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 ComPtr<ID3D12Resource> buffer;
 ComPtr<ID3D12CommandAllocator> allocator;
 ComPtr<ID3D12GraphicsCommandList> list;
 ComPtr<ID3D12Fence> fence;
 if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST,
                                            nullptr, IID_PPV_ARGS(&buffer))) ||
     FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
     FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                      IID_PPV_ARGS(&list))) ||
     FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
  return false;
 D3D12_RESOURCE_BARRIER barrier{};
 barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 barrier.Transition.pResource = texture;
 barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
 barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
 list->ResourceBarrier(1, &barrier);
 D3D12_TEXTURE_COPY_LOCATION from{}, to{};
 from.pResource = texture; from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
 to.pResource = buffer.Get(); to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint = footprint;
 list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
 barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
 barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
 list->ResourceBarrier(1, &barrier);
 if (FAILED(list->Close())) return false;
 ID3D12CommandList* submit[] = {list.Get()};
 queue->ExecuteCommandLists(1, submit);
 if (FAILED(queue->Signal(fence.Get(), 1)) || FAILED(fence->SetEventOnCompletion(1, nullptr))) return false;
 unsigned char* data = nullptr;
 if (FAILED(buffer->Map(0, nullptr, reinterpret_cast<void**>(&data)))) return false;
 bool uniform = true;
 std::memcpy(&pixel, data + footprint.Offset, 4);
 for (UINT y = 0; y < kSize; ++y)
  for (UINT x = 0; x < kSize; ++x)
   uniform = uniform && std::memcmp(data + footprint.Offset + y * footprint.Footprint.RowPitch + x * 4, &pixel, 4) == 0;
 buffer->Unmap(0, nullptr);
 return uniform;
}
}  // namespace

int main() {
 ComPtr<ID3D12Debug> debug;
 const bool debug_on = SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
 if (debug_on) debug->EnableDebugLayer();
 std::printf("D3D12 debug layer: %s\n", debug_on ? "on" : "unavailable");

 ComPtr<IDXGIFactory4> factory;
 ComPtr<IDXGIAdapter> adapter;
 ComPtr<ID3D12Device> device;
 if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
     FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
  std::printf("WARP unavailable\n");
  return 77;
 }
 ComPtr<ID3D12CommandQueue> graphics, compute;
 D3D12_COMMAND_QUEUE_DESC q{};
 if (FAILED(device->CreateCommandQueue(&q, IID_PPV_ARGS(&graphics)))) return 1;
 q.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
 if (FAILED(device->CreateCommandQueue(&q, IID_PPV_ARGS(&compute)))) return 1;

 const auto rt = texture_desc(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
 const auto plain = texture_desc(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_NONE);
 const auto depth_desc = texture_desc(DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

 ComPtr<ID3D12Resource> out_red, out_green;
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type = D3D12_HEAP_TYPE_DEFAULT;
 for (auto* target : {std::addressof(out_red), std::addressof(out_green)})
  if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &plain, D3D12_RESOURCE_STATE_COMMON,
                                             nullptr, IID_PPV_ARGS(target->GetAddressOf()))))
   return 1;

 ComPtr<ID3D12DescriptorHeap> rtvs, dsvs;
 D3D12_DESCRIPTOR_HEAP_DESC dh{};
 dh.NumDescriptors = 2; dh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
 if (FAILED(device->CreateDescriptorHeap(&dh, IID_PPV_ARGS(&rtvs)))) return 1;
 dh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
 if (FAILED(device->CreateDescriptorHeap(&dh, IID_PPV_ARGS(&dsvs)))) return 1;
 const auto rtv0 = rtvs->GetCPUDescriptorHandleForHeapStart();
 auto rtv1 = rtv0;
 rtv1.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
 const auto dsv = dsvs->GetCPUDescriptorHandleForHeapStart();

 Dx12RenderGraph graph;
 const auto red = graph.create_texture("red", rt);
 const auto depth = graph.create_texture("depth", depth_desc);
 const auto staged = graph.create_texture("staged", plain);
 const auto carried = graph.create_texture("carried", plain);
 const auto green = graph.create_texture("green", rt);
 const auto first = graph.import_texture("out_red", out_red.Get(), S::Common);
 const auto second = graph.import_texture("out_green", out_green.Get(), S::Common);
 const auto copy = [&graph](std::uint32_t to, std::uint32_t from) {
  return [&graph, to, from](ID3D12GraphicsCommandList* l) { l->CopyResource(graph.texture(to), graph.texture(from)); };
 };
 const auto clear = [](D3D12_CPU_DESCRIPTOR_HANDLE h, float r, float g) {
  return [h, r, g](ID3D12GraphicsCommandList* l) {
   const float colour[4] = {r, g, 0, 1};
   l->ClearRenderTargetView(h, colour, 0, nullptr);
  };
 };
 graph.add_pass({"clear red", Q::Graphics, {{red, S::RenderTarget}}}, clear(rtv0, 1, 0));
 graph.add_pass({"clear depth", Q::Graphics, {{depth, S::DepthWrite}}}, [dsv](ID3D12GraphicsCommandList* l) {
  l->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
 });
 graph.add_pass({"stage", Q::Graphics, {{red, S::CopySource}, {staged, S::CopyDest}}}, copy(staged, red));
 // Compute pass: copies the image and takes depth out of a graphics-only state.
 graph.add_pass({"carry", Q::Compute, {{staged, S::CopySource}, {carried, S::CopyDest}, {depth, S::ShaderRead}}, true},
                copy(carried, staged));
 graph.add_pass({"output red", Q::Graphics, {{carried, S::CopySource}, {first, S::CopyDest}}}, copy(first, carried));
 graph.add_pass({"clear green", Q::Graphics, {{green, S::RenderTarget}}}, clear(rtv1, 0, 1));
 graph.add_pass({"output green", Q::Graphics, {{green, S::CopySource}, {second, S::CopyDest}}}, copy(second, green));

 if (!graph.prepare(device.Get())) { std::printf("prepare: %s\n", graph.error().c_str()); return 2; }
 device->CreateRenderTargetView(graph.texture(red), nullptr, rtv0);
 device->CreateRenderTargetView(graph.texture(green), nullptr, rtv1);
 device->CreateDepthStencilView(graph.texture(depth), nullptr, dsv);

 std::uint32_t red_block = 0, green_block = 1;
 for (const auto& p : graph.plan().placements) {
  if (p.resource == red) red_block = p.block;
  if (p.resource == green) green_block = p.block;
 }
 if (red_block != green_block) { std::printf("FAIL: render targets did not alias\n"); return 3; }

 for (int frame = 0; frame < 3; ++frame) {
  if (graph.execute(graphics.Get(), compute.Get()) != RgStatus::Ok || graph.wait_idle() != RgStatus::Ok) {
   std::printf("execute: %s\n", graph.error().c_str());
   return 4;
  }
  UINT32 a = 0, b = 0;
  if (!read_back(device.Get(), graphics.Get(), out_red.Get(), a) ||
      !read_back(device.Get(), graphics.Get(), out_green.Get(), b) || a != 0xff0000ffu || b != 0xff00ff00u) {
   std::printf("FAIL: frame %d pixels %08x %08x\n", frame, a, b);
   return 5;
  }
 }

 ComPtr<ID3D12InfoQueue> info;
 if (debug_on && SUCCEEDED(device.As(&info))) {
  unsigned errors = 0;
  for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
   SIZE_T size = 0;
   info->GetMessage(i, nullptr, &size);
   std::vector<char> raw(size);
   auto* message = reinterpret_cast<D3D12_MESSAGE*>(raw.data());
   if (FAILED(info->GetMessage(i, message, &size))) continue;
   if (message->Severity <= D3D12_MESSAGE_SEVERITY_ERROR) {
    std::printf("D3D12: %s\n", message->pDescription);
    ++errors;
   }
  }
  std::printf("debug-layer errors: %u\n", errors);
  if (errors) return 6;
 }
 std::printf("dx12_render_graph passed\n");
 return 0;
}
