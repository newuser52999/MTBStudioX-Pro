#pragma once
// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Local planning only. No checkpoint loader, worker, memory allocation or eviction.
#include "image_budget.hpp"
#include "../../../integrations/UpscaleRegistry/provider.hpp"
#include "../../../integrations/UpscaleRegistry/temporal_window.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mtb::upscale {

struct RelayVsrPair {
 std::string_view id, dit_path, vae_path, dit_sha256, vae_sha256;
};

// Model names from pinned sd.cpp RelayVSR docs. Hashes are published 2x
// Comfy-Org pointer metadata, NOT a local file or licence verification.
// The 4x repacked DiT digest is not authoritatively verified: leave it gated.
inline constexpr std::optional<RelayVsrPair> relayvsr_pair(unsigned scale) noexcept {
 if(scale==2) return RelayVsrPair{
  "relayvsr-x2",
  "diffusion_models/relayvsr_x2_lightx2v_int8_convrot.safetensors",
  "vae/relayvsr_flash_vae_x2_fp32.safetensors",
  "240e75e0c17cf2845d559b25254a230ff7458f81449d7a8c5e7e3fb8275c7b3c",
  "b5bb0339acb5b52545911ea29a51b4c5b805776a779222b5a14591571f42e21c"};
 if(scale==4) return RelayVsrPair{
  "relayvsr-x4",
  "diffusion_models/relayvsr_x4_int8_convrot.safetensors",
  "vae/relayvsr_flash_vae_x4_fp32.safetensors",{},{}};
 return std::nullopt;
}

struct RelayVsrWindowPlan {
 unsigned output_width{},output_height{},window_size{},peak_frames{};
 std::uint64_t retained_bytes{}; // extra window frame staging beyond one image_budget()
};

// DGL caps: decoded RGB8 input <= 256 MiB and one output tensor <= 1 GiB.
// Each extra frame conservatively retains two RGBA input/output buffer pairs
// (host + transport/tensor). Existing image_budget handles first-frame
// staging and reserve. This is NOT a model/activation/codec peak estimate.
inline std::optional<RelayVsrWindowPlan> plan_relayvsr_window(
 unsigned width,unsigned height,unsigned scale,std::uint64_t frames,
 unsigned requested_window,std::uint64_t staging_bytes) noexcept {
 constexpr std::uint64_t mib=1024ULL*1024;
 if(!relayvsr_pair(scale)||!frames||requested_window<2||
    requested_window>TemporalWindowCursor::max_window||
    !width||!height||width>16384u/scale||height>16384u/scale)
  return std::nullopt;
 const unsigned ow=width*scale,oh=height*scale;
 const auto src=mtb::image_bytes(width,height),dst=mtb::image_bytes(ow,oh);
 const auto rgb_in=src/4*3,rgb_out=dst/4*3;
 const auto maximum=static_cast<unsigned>((std::min)(
    frames,static_cast<std::uint64_t>(requested_window)));
 const unsigned minimum=frames==1?1u:2u; // an overlap must make progress
 for(unsigned n=maximum;n>=minimum;--n) {
  // Dimensions and count caps bound all products below 64-bit overflow.
  const auto retained=2ULL*(n-1u)*(src+dst);
  if(rgb_in*n>256*mib||rgb_out*n>1024*mib||
     !mtb::image_budget(width,height,ow,oh,staging_bytes,retained))
   continue;
  return RelayVsrWindowPlan{ow,oh,(std::max)(2u,n),n,retained};
 }
 return std::nullopt;
}

struct RelayVsrLocalProfile {
 // Only the existing trusted artifact/runtime owner may supply this evidence.
 // Digests must be computed from the approved immutable local files.
 std::string_view dit_sha256{},vae_sha256{};
 Device device{Device::CPU};
 unsigned width{},height{},scale{},max_window{};
 bool local_files_verified{},licences_approved{},runtime_verified{};
 // Conservative simultaneous INCREMENTAL peaks, validated for every window
 // length from 1..max_window, including model residency if not already tracked.
 bool peak_validated{};
 std::uint64_t peak_host_bytes{},peak_gpu_bytes{};
};

// Read-only against the real shared ledger. No separate ledger or reservation.
// Caller must hold the ledger owner's serialization and revalidate/reserve
// both peaks before actual allocation. A returned plan is not permission to
// run a model: the actual worker, provenance and runtime remain separate.
template<class UmaLedger>
inline std::optional<RelayVsrWindowPlan> preflight_relayvsr_window(
 const UmaLedger& ledger,const std::vector<Model>& catalog,const Request& request,
 const RelayVsrLocalProfile& profile,unsigned width,unsigned height,
 std::uint64_t frames,unsigned requested_window) {
 if(request.scale!=2&&request.scale!=4)return std::nullopt;
 const auto pair=relayvsr_pair(static_cast<unsigned>(request.scale));
 if(!pair||request.id!=pair->id||pair->dit_sha256.empty()||pair->vae_sha256.empty()||
    !profile.local_files_verified||!profile.licences_approved||
    !profile.runtime_verified||!profile.peak_validated||
    profile.dit_sha256!=pair->dit_sha256||profile.vae_sha256!=pair->vae_sha256||
    profile.scale!=static_cast<unsigned>(request.scale)||profile.device!=request.device||
    profile.width!=width||profile.height!=height||
    (request.device!=Device::CPU&&request.device!=Device::GPU)||
    profile.max_window<2||profile.max_window>TemporalWindowCursor::max_window||
    requested_window<2||requested_window>TemporalWindowCursor::max_window||
    !ledger.is_initialized())return std::nullopt;
 const auto decision=choose(catalog,request);
 if(decision.status!=Status::Ready||decision.backend!=Backend::ExternalModel)
  return std::nullopt;
 const auto& budget=ledger.budget();
 if(!budget.valid||budget.physical_estimated||!budget.os_available_known)
  return std::nullopt;
 const auto available=ledger.available_budget_bytes();
 if(!profile.peak_host_bytes||profile.peak_host_bytes>available||
    profile.peak_gpu_bytes>available-profile.peak_host_bytes)return std::nullopt;
 if(request.device==Device::CPU) {
  if(profile.peak_gpu_bytes)return std::nullopt;
 } else {
  const auto gpu_used=ledger.telemetry().gpu_allocated_bytes;
  if(!profile.peak_gpu_bytes||!budget.live_gpu_budget||
     gpu_used>budget.effective_gpu_cap_bytes||
     profile.peak_gpu_bytes>budget.effective_gpu_cap_bytes-gpu_used)
   return std::nullopt;
 }
 return plan_relayvsr_window(width,height,profile.scale,frames,
    (std::min)(requested_window,profile.max_window),profile.peak_host_bytes);
}
} // namespace mtb::upscale
