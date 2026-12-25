#pragma once
// Application-facing renderer adapter: the app draws its scene at render
// resolution into four targets, the render graph hands them to the temporal
// upscaler (dx12_temporal_upscale.hpp) and writes the app's output texture.
// Colour R16G16B16A16_FLOAT, depth R32_FLOAT linear view depth (colour target,
// not a depth buffer), motion R16G16_FLOAT (current to previous, render pixels,
// no jitter), reactive R8_UNORM, optional world normals R16G16B16A16_SNORM.
// No PQ encode or swap chain here.
#include "dx12_render_graph.hpp"
#include "dx12_temporal_upscale.hpp"
#include "lsr_frame_state.hpp"

namespace mtb::lsr {

struct SceneTargets {
 D3D12_CPU_DESCRIPTOR_HANDLE color{}, depth{}, motion{}, reactive{}, normal{};  // normal: Config::normals
 std::uint32_t width = 0, height = 0;
};

class Dx12LsrRenderer {
public:
 // Records the scene into `targets`; every target must be fully written.
 using Scene = std::function<void(ID3D12GraphicsCommandList*, const SceneTargets&, const FrameInfo&)>;

 struct Config {
  std::uint32_t render_width = 0, render_height = 0;
  RgQueue upscale_queue = RgQueue::Compute;
  unsigned frames_in_flight = 2;                 // 1..3 (upscaler limit)
  DWORD wait_ms = 5000;
  memory::MtbUmaMemoryManager* ledger = nullptr;
  bool normals = false;                          // add the normal target and rejection
 };

 Dx12LsrRenderer() = default;
 Dx12LsrRenderer(const Dx12LsrRenderer&) = delete;
 Dx12LsrRenderer& operator=(const Dx12LsrRenderer&) = delete;
 ~Dx12LsrRenderer() { stop(); }

 // `output`: typed-store float texture with ALLOW_UNORDERED_ACCESS, in `output_state`.
 // Also used to resize and to rebuild on a new device after DeviceLost.
 bool start(ID3D12Device* device, const void* shader, std::size_t size, const Config& config,
            ID3D12Resource* output, RgState output_state) {
  stop();
  if (!device || !output || config.frames_in_flight < 1 ||
      config.frames_in_flight > Dx12TemporalUpscaler::kFramesInFlight)
   return fail("bad device, output or frames_in_flight");
  const auto out = output->GetDesc();
  config_ = config;
  output_width_ = static_cast<std::uint32_t>(out.Width);
  output_height_ = out.Height;
  upscaler_ = std::make_unique<Dx12TemporalUpscaler>();
  if (!upscaler_->start(device, shader, size, config.render_width, config.render_height, output_width_, output_height_)) {
   stop();
   return fail("upscaler start failed (sizes or shader)");
  }
  if (config.ledger) {   // the upscaler's history; the graph tracks its own heaps
   constexpr std::uint64_t id = 0x5550000000000000ull;
   const auto tracked = config.ledger->track_allocation(id, "temporal upscaler history", memory::UmaDomain::GpuRender,
                                                        memory::EvictionPriority::High, upscaler_->allocation_bytes());
   if (!tracked) { stop(); return fail("UMA budget: " + tracked.error().message); }
   ledger_serial_ = *config.ledger->allocation_serial(id);
   ledger_ = config.ledger;
  }
  graph_ = std::make_unique<Dx12RenderGraph>();
  auto& g = *graph_;
  const DXGI_FORMAT formats[5] = {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT,
                                  DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R16G16B16A16_SNORM};
  const char* names[5] = {"color", "depth", "motion", "reactive", "normal"};
  target_count_ = config.normals ? 5 : 4;
  for (int i = 0; i < target_count_; ++i) {
   D3D12_RESOURCE_DESC d{};
   d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
   d.Width = config.render_width; d.Height = config.render_height; d.DepthOrArraySize = 1; d.MipLevels = 1;
   d.Format = formats[i]; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
   inputs_[i] = g.create_texture(names[i], d);
  }
  const auto result = g.import_texture("output", output, output_state);
  RgPass scene{"scene", RgQueue::Graphics, {}, false};
  RgPass upscale{"upscale", config.upscale_queue, {}, false};
  for (int i = 0; i < target_count_; ++i) {
   const auto id = inputs_[i];
   scene.accesses.push_back({id, RgState::RenderTarget});
   upscale.accesses.push_back({id, RgState::ShaderRead});
  }
  upscale.accesses.push_back({result, RgState::UnorderedAccess});
  g.add_pass(scene, [this](ID3D12GraphicsCommandList* list) { if (scene_) (*scene_)(list, targets_, info_); });
  g.add_pass(upscale, [this, result](ID3D12GraphicsCommandList* list) {
   Dx12TemporalUpscaler::Frame f;
   f.color = graph_->resource(inputs_[0]); f.depth = graph_->resource(inputs_[1]);
   f.motion = graph_->resource(inputs_[2]); f.reactive = graph_->resource(inputs_[3]);
   f.output = graph_->resource(result);
   if (config_.normals) f.normal = graph_->resource(inputs_[4]);
   f.render_width = config_.render_width; f.render_height = config_.render_height;
   f.jitter = info_.jitter; f.reset = info_.reset != kResetNone;
   temporal::UpscaleSettings settings{};
   settings.hdr = hdr_;
   settings.exposure = info_.exposure;
   recorded_ = upscaler_->record(list, f, settings);
  });
  Dx12GraphOptions options;
  options.frames_in_flight = config.frames_in_flight;
  options.wait_ms = config.wait_ms;
  options.ledger = config.ledger;
  if (!g.prepare(device, options)) { const auto why = g.error(); stop(); return fail(why); }

  D3D12_DESCRIPTOR_HEAP_DESC h{};
  h.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
  h.NumDescriptors = 5;
  if (FAILED(device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&rtvs_)))) { stop(); return fail("descriptor heap failed"); }
  const auto step = device->GetDescriptorHandleIncrementSize(h.Type);
  D3D12_CPU_DESCRIPTOR_HANDLE* handles[5] = {&targets_.color, &targets_.depth, &targets_.motion, &targets_.reactive,
                                             &targets_.normal};
  targets_ = {};
  for (int i = 0; i < target_count_; ++i) {
   *handles[i] = rtvs_->GetCPUDescriptorHandleForHeapStart();
   handles[i]->ptr += static_cast<SIZE_T>(i) * step;
   device->CreateRenderTargetView(g.resource(inputs_[i]), nullptr, *handles[i]);
  }
  targets_.width = config.render_width;
  targets_.height = config.render_height;
  return true;
 }

 RgStatus render(ID3D12CommandQueue* graphics, ID3D12CommandQueue* compute, bool hdr, bool camera_cut, float exposure,
                 const Scene& scene) {
  if (!graph_) { error_ = "not started"; return RgStatus::Error; }
  const FrameRequest request{config_.render_width, config_.render_height, output_width_, output_height_,
                             hdr, camera_cut, exposure};
  const auto info = state_.peek(request);
  if (!info) { error_ = "invalid frame request"; return RgStatus::Error; }
  info_ = *info; hdr_ = hdr; scene_ = &scene; recorded_ = false;
  const auto status = graph_->execute(graphics, compute);
  scene_ = nullptr;
  if (status != RgStatus::Ok || !recorded_) {
   if (status != RgStatus::Timeout) upscaler_->invalidate();   // its history may not match the GPU
   // A recorded but unsubmitted dispatch shifts the upscaler's descriptor ring: drain first.
   if (status == RgStatus::Error && recorded_) static_cast<void>(graph_->wait_idle());
   error_ = status != RgStatus::Ok ? graph_->error() : "upscaler refused its inputs";
   if (status == RgStatus::DeviceLost) state_.request_reset(kResetDeviceRecovery);
   return status != RgStatus::Ok ? status : RgStatus::Error;
  }
  state_.commit(request);
  return RgStatus::Ok;
 }

 RgStatus wait_idle() { return graph_ ? graph_->wait_idle() : RgStatus::Ok; }

 void stop() {
  scene_ = nullptr;
  // If the GPU is stuck, its objects must stay alive: leak rather than release.
  if (graph_ && graph_->wait_idle() == RgStatus::Timeout) static_cast<void>(upscaler_.release());
  graph_.reset();
  upscaler_.reset();
  rtvs_.Reset();
  if (ledger_) static_cast<void>(ledger_->release_allocation(0x5550000000000000ull, ledger_serial_));
  ledger_ = nullptr;
 }

 [[nodiscard]] const FrameInfo& last_frame() const { return info_; }
 [[nodiscard]] const Dx12RenderGraph* graph() const { return graph_.get(); }
 [[nodiscard]] const std::string& error() const { return error_; }

private:
 bool fail(std::string why) { error_ = std::move(why); return false; }

 Config config_;
 FrameState state_;          // survives start(), so resize and recovery reset history
 FrameInfo info_;
 SceneTargets targets_;
 std::uint32_t inputs_[5] = {0, 0, 0, 0, 0};
 int target_count_ = 4;
 memory::MtbUmaMemoryManager* ledger_ = nullptr;
 std::uint64_t ledger_serial_ = 0;
 std::uint32_t output_width_ = 0, output_height_ = 0;
 std::unique_ptr<Dx12TemporalUpscaler> upscaler_;
 std::unique_ptr<Dx12RenderGraph> graph_;
 Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvs_;
 const Scene* scene_ = nullptr;
 bool hdr_ = false, recorded_ = false;
 std::string error_;
};

}  // namespace mtb::lsr
