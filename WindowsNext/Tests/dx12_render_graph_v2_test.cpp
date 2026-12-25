// Render graph V2 and the LSR renderer adapter on real D3D12 queues.
//   dx12_render_graph_v2_test <lsr_temporal_upscale.cso> [--hardware]
// Default adapter is WARP. --hardware uses the first physical adapter and
// reports it; without one the run exits 77 and proves nothing about hardware.
#include "../Source/Core/dx12_lsr_renderer.hpp"
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace mtb::lsr;
using Microsoft::WRL::ComPtr;
using S = RgState;
using Q = RgQueue;

#define REQUIRE(c, code) do { if (!(c)) { std::printf("FAIL %d line %d: %s\n", code, __LINE__, #c); return code; } } while (0)

namespace {
struct Gpu {
 ComPtr<ID3D12Device> device;
 ComPtr<ID3D12CommandQueue> graphics, compute;
};

bool create(bool hardware, Gpu& g) {
 ComPtr<IDXGIFactory4> factory;
 ComPtr<IDXGIAdapter1> adapter;
 if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
 if (hardware) {
  for (UINT i = 0;; ++i) {
   adapter.Reset();
   if (FAILED(factory->EnumAdapters1(i, &adapter))) return false;
   DXGI_ADAPTER_DESC1 d{};
   if (FAILED(adapter->GetDesc1(&d)) || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
   if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.device)))) {
    LARGE_INTEGER version{};
    adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version);
    std::printf("PHYSICAL ADAPTER: %ls vendor=%04x device=%04x driver=%u.%u.%u.%u\n", d.Description, d.VendorId,
                d.DeviceId, HIWORD(version.HighPart), LOWORD(version.HighPart), HIWORD(version.LowPart),
                LOWORD(version.LowPart));
    break;
   }
  }
 } else {
  ComPtr<IDXGIAdapter> warp;
  if (FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
      FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.device))))
   return false;
  std::printf("ADAPTER: WARP (software, not hardware verification)\n");
 }
 D3D12_COMMAND_QUEUE_DESC q{};
 if (FAILED(g.device->CreateCommandQueue(&q, IID_PPV_ARGS(&g.graphics)))) return false;
 q.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
 return SUCCEEDED(g.device->CreateCommandQueue(&q, IID_PPV_ARGS(&g.compute)));
}

D3D12_RESOURCE_DESC buffer_desc(UINT64 bytes) {
 D3D12_RESOURCE_DESC d{};
 d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
 d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
 d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 return d;
}
ComPtr<ID3D12Resource> committed(ID3D12Device* d, D3D12_HEAP_TYPE type, const D3D12_RESOURCE_DESC& desc,
                                 D3D12_RESOURCE_STATES state) {
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type = type;
 ComPtr<ID3D12Resource> r;
 d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&r));
 return r;
}
// One-off direct list, executed and waited for.
template <class F> bool run_now(Gpu& g, F record) {
 ComPtr<ID3D12CommandAllocator> a;
 ComPtr<ID3D12GraphicsCommandList> l;
 ComPtr<ID3D12Fence> f;
 if (FAILED(g.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a))) ||
     FAILED(g.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a.Get(), nullptr, IID_PPV_ARGS(&l))) ||
     FAILED(g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f))))
  return false;
 record(l.Get());
 if (FAILED(l->Close())) return false;
 ID3D12CommandList* submit[] = {l.Get()};
 g.graphics->ExecuteCommandLists(1, submit);
 return SUCCEEDED(g.graphics->Signal(f.Get(), 1)) && SUCCEEDED(f->SetEventOnCompletion(1, nullptr));
}
void barrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
 D3D12_RESOURCE_BARRIER x{};
 x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 x.Transition.pResource = r;
 x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
 x.Transition.StateBefore = a; x.Transition.StateAfter = b;
 l->ResourceBarrier(1, &x);
}

// Buffers through graphics -> compute -> graphics with more frames than slots,
// a persistent texture, timestamps and the UMA ledger.
int buffers_and_frames(Gpu& g) {
 constexpr UINT64 kBytes = 65536;
 auto upload = committed(g.device.Get(), D3D12_HEAP_TYPE_UPLOAD, buffer_desc(kBytes), D3D12_RESOURCE_STATE_GENERIC_READ);
 auto source = committed(g.device.Get(), D3D12_HEAP_TYPE_DEFAULT, buffer_desc(kBytes), D3D12_RESOURCE_STATE_COMMON);
 auto result = committed(g.device.Get(), D3D12_HEAP_TYPE_DEFAULT, buffer_desc(kBytes), D3D12_RESOURCE_STATE_COMMON);
 auto back = committed(g.device.Get(), D3D12_HEAP_TYPE_READBACK, buffer_desc(kBytes), D3D12_RESOURCE_STATE_COPY_DEST);
 D3D12_RESOURCE_DESC t{};
 t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 t.Width = 16; t.Height = 16; t.DepthOrArraySize = 1; t.MipLevels = 1;
 t.Format = DXGI_FORMAT_R8G8B8A8_UNORM; t.SampleDesc.Count = 1;
 auto kept = committed(g.device.Get(), D3D12_HEAP_TYPE_DEFAULT, t, D3D12_RESOURCE_STATE_COMMON);
 REQUIRE(upload && source && result && back && kept, 10);
 unsigned char* data = nullptr;
 REQUIRE(SUCCEEDED(upload->Map(0, nullptr, reinterpret_cast<void**>(&data))), 11);
 for (UINT64 i = 0; i < kBytes; ++i) data[i] = static_cast<unsigned char>(i * 7 + 3);
 upload->Unmap(0, nullptr);
 REQUIRE(run_now(g, [&](ID3D12GraphicsCommandList* l) { l->CopyResource(source.Get(), upload.Get()); }), 12);

 mtb::memory::MtbUmaMemoryManager ledger;
 mtb::memory::UmaManagerConfig config;
 config.platform.estimated_gpu_cap_bytes = 1ull << 30;
 REQUIRE(ledger.initialize(config), 13);
 {
  Dx12RenderGraph graph;
  const auto in = graph.import_buffer("source", source.Get());
  const auto a = graph.create_buffer("a", kBytes);
  const auto b = graph.create_buffer("b", kBytes);
  const auto out = graph.import_buffer("result", result.Get());
  const auto keep = graph.import_texture("kept", kept.Get(), S::Common, true);
  const auto copy = [&graph](std::uint32_t to, std::uint32_t from) {
   return [&graph, to, from](ID3D12GraphicsCommandList* l) {
    l->CopyResource(graph.resource(to), graph.resource(from));
   };
  };
  graph.add_pass({"in", Q::Graphics, {{in, S::CopySource}, {a, S::CopyDest}}}, copy(a, in));
  graph.add_pass({"compute", Q::Compute, {{a, S::CopySource}, {b, S::CopyDest}}}, copy(b, a));
  graph.add_pass({"out", Q::Graphics, {{b, S::CopySource}, {out, S::CopyDest}}}, copy(out, b));
  graph.add_pass({"leave", Q::Graphics, {{keep, S::CopySource}}, true}, {});
  Dx12GraphOptions options;
  options.frames_in_flight = 3;
  options.ledger = &ledger;
  REQUIRE(graph.prepare(g.device.Get(), options), 14);
  REQUIRE(ledger.telemetry().gpu_allocated_bytes == graph.transient_bytes() && graph.transient_bytes(), 15);
  for (int i = 0; i < 24; ++i) REQUIRE(graph.execute(g.graphics.Get(), g.compute.Get()) == RgStatus::Ok, 16);
  REQUIRE(graph.wait_idle() == RgStatus::Ok && graph.frames_submitted() == 24, 17);
  REQUIRE(graph.plan().final_states[keep] == S::CopySource, 18);
  REQUIRE(graph.timings().size() == 4, 19);
  for (const auto& timing : graph.timings()) {
   REQUIRE(timing.milliseconds >= 0 && timing.milliseconds < 10000, 20);
   std::printf("timing pass=%u queue=%d ms=%.4f\n", timing.pass, static_cast<int>(timing.queue), timing.milliseconds);
  }
  std::printf("transient heap bytes=%llu\n", static_cast<unsigned long long>(graph.transient_bytes()));
 }
 REQUIRE(ledger.telemetry().gpu_allocated_bytes == 0, 21);
 REQUIRE(run_now(g, [&](ID3D12GraphicsCommandList* l) { l->CopyResource(back.Get(), result.Get()); }), 22);
 REQUIRE(SUCCEEDED(back->Map(0, nullptr, reinterpret_cast<void**>(&data))), 23);
 bool same = true;
 for (UINT64 i = 0; i < kBytes; ++i) same = same && data[i] == static_cast<unsigned char>(i * 7 + 3);
 back->Unmap(0, nullptr);
 REQUIRE(same, 24);

 // A budget that cannot hold the transients is refused and leaves nothing tracked.
 mtb::memory::MtbUmaMemoryManager tiny;
 config.platform.estimated_gpu_cap_bytes = 4096;
 REQUIRE(tiny.initialize(config), 25);
 {
  Dx12RenderGraph graph;
  const auto a = graph.create_buffer("a", kBytes);
  graph.add_pass({"w", Q::Graphics, {{a, S::CopyDest}}, true}, {});
  Dx12GraphOptions options;
  options.ledger = &tiny;
  REQUIRE(!graph.prepare(g.device.Get(), options), 26);
 }
 REQUIRE(tiny.telemetry().gpu_allocated_bytes == 0, 27);
 return 0;
}

// A GPU held up by an unsignalled fence must give Timeout, then recover.
int bounded_wait(Gpu& g) {
 ComPtr<ID3D12Fence> blocker;
 REQUIRE(SUCCEEDED(g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&blocker))), 30);
 Dx12RenderGraph graph;
 graph.add_pass({"work", Q::Graphics, {}, true}, {});
 Dx12GraphOptions options;
 options.frames_in_flight = 1;
 options.wait_ms = 100;
 REQUIRE(graph.prepare(g.device.Get(), options), 31);
 REQUIRE(SUCCEEDED(g.graphics->Wait(blocker.Get(), 1)), 32);
 REQUIRE(graph.execute(g.graphics.Get(), nullptr) == RgStatus::Ok, 33);
 const auto start = GetTickCount64();
 REQUIRE(graph.execute(g.graphics.Get(), nullptr) == RgStatus::Timeout, 34);
 REQUIRE(GetTickCount64() - start < 3000 && graph.frames_submitted() == 1, 35);
 REQUIRE(SUCCEEDED(blocker->Signal(1)), 36);
 REQUIRE(graph.execute(g.graphics.Get(), nullptr) == RgStatus::Ok, 37);
 REQUIRE(graph.wait_idle() == RgStatus::Ok, 38);
 return 0;
}

// Upscale a flat scene: the output must keep its colour, on either queue,
// across camera cuts, HDR changes and a resize.
int renderer(Gpu& g, const std::vector<char>& code) {
 constexpr UINT ow = 128, oh = 96;
 D3D12_RESOURCE_DESC d{};
 d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 d.Width = ow; d.Height = oh; d.DepthOrArraySize = 1; d.MipLevels = 1;
 d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.SampleDesc.Count = 1;
 d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
 auto output = committed(g.device.Get(), D3D12_HEAP_TYPE_DEFAULT, d, D3D12_RESOURCE_STATE_COMMON);
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT at{};
 UINT64 bytes = 0;
 g.device->GetCopyableFootprints(&d, 0, 1, 0, &at, nullptr, nullptr, &bytes);
 auto back = committed(g.device.Get(), D3D12_HEAP_TYPE_READBACK, buffer_desc(bytes), D3D12_RESOURCE_STATE_COPY_DEST);
 REQUIRE(output && back, 40);

 float colour[4] = {0.25f, 0.5f, 0.75f, 1};
 const Dx12LsrRenderer::Scene scene = [&colour](ID3D12GraphicsCommandList* l, const SceneTargets& t, const FrameInfo&) {
  const float depth[4] = {10, 0, 0, 0}, zero[4] = {0, 0, 0, 0};
  l->ClearRenderTargetView(t.color, colour, 0, nullptr);
  l->ClearRenderTargetView(t.depth, depth, 0, nullptr);
  l->ClearRenderTargetView(t.motion, zero, 0, nullptr);
  l->ClearRenderTargetView(t.reactive, zero, 0, nullptr);
  const float facing[4] = {0, 0, 1, 0};
  if (t.normal.ptr) l->ClearRenderTargetView(t.normal, facing, 0, nullptr);
 };
 const auto matches = [&]() {
  if (!run_now(g, [&](ID3D12GraphicsCommandList* l) {
       barrier(l, output.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE);
       D3D12_TEXTURE_COPY_LOCATION to{}, from{};
       from.pResource = output.Get(); from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
       to.pResource = back.Get(); to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint = at;
       l->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
       barrier(l, output.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
      }))
   return false;
  unsigned char* raw = nullptr;
  if (FAILED(back->Map(0, nullptr, reinterpret_cast<void**>(&raw)))) return false;
  float worst = 0;
  for (UINT y = 0; y < oh; ++y)
   for (UINT x = 0; x < ow; ++x) {
    float pixel[4];
    std::memcpy(pixel, raw + at.Offset + y * at.Footprint.RowPitch + x * 16, 16);
    for (int c = 0; c < 3; ++c) {
     const float e = pixel[c] > colour[c] ? pixel[c] - colour[c] : colour[c] - pixel[c];
     if (!(e <= worst)) worst = e;
    }
   }
  back->Unmap(0, nullptr);
  std::printf("upscaled flat colour, worst error %.5f\n", static_cast<double>(worst));
  return worst <= 0.01f;
 };

 mtb::memory::MtbUmaMemoryManager ledger;
 mtb::memory::UmaManagerConfig budget;
 budget.platform.estimated_gpu_cap_bytes = 1ull << 30;
 REQUIRE(ledger.initialize(budget), 41);
 Dx12LsrRenderer renderer_;
 for (const Q queue : {Q::Compute, Q::Graphics}) {
  Dx12LsrRenderer::Config config;
  config.render_width = 64; config.render_height = 48; config.upscale_queue = queue; config.frames_in_flight = 3;
  config.normals = queue == Q::Compute;
  config.ledger = &ledger;
  REQUIRE(renderer_.start(g.device.Get(), code.data(), code.size(), config, output.Get(), S::Common), 42);
  for (int i = 0; i < 10; ++i)
   REQUIRE(renderer_.render(g.graphics.Get(), g.compute.Get(), false, false, 1.0f, scene) == RgStatus::Ok, 43);
  REQUIRE(renderer_.last_frame().reset == kResetNone, 44);
  REQUIRE(renderer_.wait_idle() == RgStatus::Ok && matches(), 45);
  REQUIRE(ledger.telemetry().gpu_allocated_bytes > renderer_.graph()->transient_bytes(), 54);
  std::printf("tracked GPU bytes=%llu\n", static_cast<unsigned long long>(ledger.telemetry().gpu_allocated_bytes));
  // An exposure change must not change the output of an HDR frame.
  for (const float e : {1.0f, 1.0f, 4.0f, 0.25f})
   REQUIRE(renderer_.render(g.graphics.Get(), g.compute.Get(), true, false, e, scene) == RgStatus::Ok, 55);
  REQUIRE(renderer_.wait_idle() == RgStatus::Ok && matches(), 56);
  REQUIRE(renderer_.render(g.graphics.Get(), g.compute.Get(), false, false, 1.0f, scene) == RgStatus::Ok, 57);
  colour[0] = 0.9f;
  REQUIRE(renderer_.render(g.graphics.Get(), g.compute.Get(), false, true, 1.0f, scene) == RgStatus::Ok, 46);
  REQUIRE(renderer_.last_frame().reset == kResetCameraCut && renderer_.wait_idle() == RgStatus::Ok && matches(), 47);
  REQUIRE(renderer_.render(g.graphics.Get(), g.compute.Get(), true, false, 1.0f, scene) == RgStatus::Ok, 48);
  REQUIRE(renderer_.last_frame().reset == kResetHdrChange && renderer_.wait_idle() == RgStatus::Ok && matches(), 49);
  config.render_width = 96; config.render_height = 72;
  REQUIRE(renderer_.start(g.device.Get(), code.data(), code.size(), config, output.Get(), S::Common), 50);
  REQUIRE(renderer_.render(g.graphics.Get(), g.compute.Get(), true, false, 1.0f, scene) == RgStatus::Ok, 51);
  REQUIRE((renderer_.last_frame().reset & kResetResize) != 0, 52);
  REQUIRE(renderer_.wait_idle() == RgStatus::Ok && matches(), 53);
  colour[0] = 0.25f;
 }
 renderer_.stop();
 REQUIRE(ledger.telemetry().gpu_allocated_bytes == 0, 58);
 return 0;
}

// A removed device is reported as DeviceLost and everything rebuilds on a new one.
int device_loss(bool hardware, Gpu& g) {
 {
  Dx12RenderGraph graph;
  graph.add_pass({"work", Q::Graphics, {}, true}, {});
  REQUIRE(graph.prepare(g.device.Get()), 60);
  REQUIRE(graph.execute(g.graphics.Get(), nullptr) == RgStatus::Ok && graph.wait_idle() == RgStatus::Ok, 61);
#ifdef __ID3D12Device5_INTERFACE_DEFINED__
  ComPtr<ID3D12Device5> five;
  if (FAILED(g.device.As(&five))) { std::printf("device removal not available: skipped\n"); return 0; }
  five->RemoveDevice();
#else
  std::printf("device removal needs ID3D12Device5: skipped\n");
  return 0;
#endif
  REQUIRE(graph.execute(g.graphics.Get(), nullptr) == RgStatus::DeviceLost, 62);
  REQUIRE(graph.wait_idle() == RgStatus::DeviceLost, 63);
 }
 g = Gpu{};
 REQUIRE(create(hardware, g), 64);
 Dx12RenderGraph graph;
 graph.add_pass({"work", Q::Graphics, {}, true}, {});
 REQUIRE(graph.prepare(g.device.Get()), 65);
 REQUIRE(graph.execute(g.graphics.Get(), nullptr) == RgStatus::Ok && graph.wait_idle() == RgStatus::Ok, 66);
 std::printf("device removal and rebuild: ok\n");
 return 0;
}

int debug_errors(ID3D12Device* device) {
 ComPtr<ID3D12InfoQueue> info;
 if (FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) return 0;
 int errors = 0;
 for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
  SIZE_T size = 0;
  info->GetMessage(i, nullptr, &size);
  std::vector<char> raw(size);
  auto* m = reinterpret_cast<D3D12_MESSAGE*>(raw.data());
  if (FAILED(info->GetMessage(i, m, &size)) || m->Severity > D3D12_MESSAGE_SEVERITY_ERROR) continue;
  std::printf("D3D12: %s\n", m->pDescription);
  ++errors;
 }
 return errors;
}
}  // namespace

int main(int argc, char** argv) {
 if (argc < 2) { std::printf("usage: %s <shader.cso> [--hardware]\n", argv[0]); return 1; }
 const bool hardware = argc > 2 && std::string(argv[2]) == "--hardware";
 std::ifstream in(argv[1], std::ios::binary);
 const std::vector<char> code((std::istreambuf_iterator<char>(in)), {});
 REQUIRE(!code.empty(), 2);
 ComPtr<ID3D12Debug> debug;
 const bool debug_on = SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
 if (debug_on) debug->EnableDebugLayer();
 std::printf("D3D12 debug layer: %s\n", debug_on ? "on" : "unavailable");
 Gpu g;
 if (!create(hardware, g)) { std::printf("requested adapter unavailable\n"); return 77; }

 if (const int r = buffers_and_frames(g)) { debug_errors(g.device.Get()); return r; }
 if (const int r = bounded_wait(g)) { debug_errors(g.device.Get()); return r; }
 if (const int r = renderer(g, code)) { debug_errors(g.device.Get()); return r; }
 const int errors = debug_errors(g.device.Get());
 std::printf("debug-layer errors: %d\n", errors);
 REQUIRE(errors == 0, 3);
 if (const int r = device_loss(hardware, g)) return r;
 std::printf("dx12_render_graph_v2 passed\n");
 return 0;
}
