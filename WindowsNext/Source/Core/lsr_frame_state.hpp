#pragma once
// Per-frame temporal inputs for an upscaler: jitter, projection offset, mip
// bias, exposure and the reasons history must restart. Portable. Original code.
// Jitter and mip bias come from lsr_temporal_upscale.hpp (the FSR conventions).
#include "lsr_temporal_upscale.hpp"
#include <cmath>
#include <cstdint>
#include <optional>

namespace mtb::lsr {

enum HistoryReset : std::uint32_t {
 kResetNone = 0, kResetFirstFrame = 1, kResetResize = 2, kResetCameraCut = 4,
 kResetHdrChange = 8, kResetDeviceRecovery = 16, kResetRequested = 32
};

struct FrameRequest {
 std::uint32_t render_width = 0, render_height = 0, output_width = 0, output_height = 0;
 bool hdr = false;          // linear HDR scene colour
 bool camera_cut = false;
 float exposure = 1.0f;     // carried for FSR; the analytical upscaler does not read it
};

struct FrameInfo {
 std::uint64_t index = 0;
 temporal::Jitter2 jitter{};
 float projection_x = 0, projection_y = 0;   // add to the projection's clip-space offset
 float mip_bias = 0, exposure = 1;
 std::uint32_t reset = kResetNone;
};

class FrameState {
public:
 // Describes the next frame without changing anything; commit() once it was submitted.
 [[nodiscard]] std::optional<FrameInfo> peek(const FrameRequest& r) const {
  if (!r.render_width || !r.render_height || r.output_width < r.render_width || r.output_height < r.render_height ||
      r.output_width > 16384 || r.output_height > 16384 || !std::isfinite(r.exposure) || !(r.exposure > 0))
   return std::nullopt;
  FrameInfo f;
  f.index = index_;
  f.jitter = temporal::jitter_offset(index_, temporal::jitter_phase_count(r.render_width, r.output_width));
  f.projection_x = 2.0f * f.jitter.x / static_cast<float>(r.render_width);
  f.projection_y = -2.0f * f.jitter.y / static_cast<float>(r.render_height);
  f.mip_bias = temporal::texture_mip_bias(r.render_width, r.output_width);
  f.exposure = r.exposure;
  f.reset = pending_;
  if (!last_) f.reset |= kResetFirstFrame;
  else {
   if (last_->render_width != r.render_width || last_->render_height != r.render_height ||
       last_->output_width != r.output_width || last_->output_height != r.output_height)
    f.reset |= kResetResize;
   if (last_->hdr != r.hdr) f.reset |= kResetHdrChange;
  }
  if (r.camera_cut) f.reset |= kResetCameraCut;
  return f;
 }
 void commit(const FrameRequest& r) { last_ = r; pending_ = kResetNone; ++index_; }
 void request_reset(std::uint32_t reason = kResetRequested) { pending_ |= reason; }

private:
 std::optional<FrameRequest> last_;
 std::uint64_t index_ = 0;
 std::uint32_t pending_ = kResetNone;
};

}  // namespace mtb::lsr
