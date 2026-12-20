#pragma once
// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// SPDX-License-Identifier: Apache-2.0
// Endpoint overlap scheduling adapted from RelayVSR (Xijun Wang et al.),
// refvsr_inference/runtime/streaming.py at a9c72a88f4c68c3df31f315ea8972feba640e3d0.
// See RELAYVSR-LICENSE and README.md. Planning only: no model or frame allocation.
#include <cstdint>
#include <optional>

namespace mtb::upscale {
struct TemporalWindow {
 std::uint64_t first;
 unsigned count;
 unsigned skip_output; // Still decode the overlap to rebuild history.
};

class TemporalWindowCursor {
public:
 // Deliberately cap lookahead at the upstream default; actual memory admission
 // belongs to MTB's shared UMA ledger, not this cursor.
 static constexpr unsigned max_window = 16;
 explicit constexpr TemporalWindowCursor(std::uint64_t frames, unsigned window = max_window) noexcept
  : frames_(frames), window_(window) {}
 constexpr bool valid() const noexcept {
  return frames_ != 0 && window_ >= 2 && window_ <= max_window;
 }
 constexpr std::optional<TemporalWindow> next() noexcept {
  if (!valid() || done_) return std::nullopt;
  const auto remaining = frames_ - first_;
  const auto count = remaining < window_ ? static_cast<unsigned>(remaining) : window_;
  const TemporalWindow result{first_, count, first_ == 0 ? 0u : 1u};
  if (remaining <= window_) done_ = true;
  else first_ += count - 1u; // Retain the endpoint for the next window.
  return result;
 }
private:
 std::uint64_t frames_;
 unsigned window_;
 std::uint64_t first_ = 0;
 bool done_ = false;
};
}
