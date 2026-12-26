// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace mtb::audio {
// Per-source direct-path approximation. The caller supplies a normalized
// obstruction estimate from geometry; this is not a ray tracer or reverb.
// All methods must be called on the owning audio thread. No dynamic storage.
class SpatialOcclusionFilter {
    unsigned rate_{};
    unsigned channels_{};
    std::array<double,2> history_{};
    double alpha_{1}, gain_{1}, target_alpha_{1}, target_gain_{1};
    std::uint32_t remaining_{};
public:
    // Call only on voice creation or format changes; resets the filter.
    [[nodiscard]] bool reset(unsigned rate, unsigned channels) noexcept {
        if (rate < 8000 || rate > 192000 || (channels != 1 && channels != 2)) return false;
        rate_ = rate; channels_ = channels; history_ = {};
        alpha_ = gain_ = target_alpha_ = target_gain_ = 1;
        remaining_ = 0;
        return true;
    }
    // Full obstruction: -14 dB DC gain (0.2) and 800 Hz digital -3 dB cutoff.
    // Intermediate values are an artistic log-coefficient interpolation.
    // Ramp length is PCM frames, not simulation ticks. Repeated target updates
    // do not restart an in-flight ramp. Zero frames requests an immediate change.
    [[nodiscard]] bool set_target(double obstruction, std::uint32_t ramp_frames) noexcept {
        if (!rate_ || !std::isfinite(obstruction) || obstruction < 0 || obstruction > 1 ||
            ramp_frames > rate_) return false;
        // |H(w)|^2 = a^2 / (a^2 + 4(1-a)sin^2(w/2)); solve for a.
        const double s = std::sin(std::numbers::pi_v<double>*800.0/static_cast<double>(rate_));
        const double a = 2*s/(std::hypot(1.0,s)+s);
        const double next_alpha = std::pow(a,obstruction);
        const double next_gain = 1.0-0.8*obstruction;
        if (ramp_frames && next_alpha == target_alpha_ && next_gain == target_gain_) return true;
        target_alpha_ = next_alpha; target_gain_ = next_gain;
        remaining_ = ramp_frames;
        if (!remaining_) { alpha_ = target_alpha_; gain_ = target_gain_; }
        return true;
    }
    // Normalized PCM, interleaved mono/stereo. Malformed shape is rejected
    // before touching PCM or state. Nonfinite samples become silence.
    [[nodiscard]] bool process(std::span<float> pcm) noexcept {
        if (!rate_ || pcm.size()%channels_ != 0) return false;
        for (std::size_t i=0; i<pcm.size(); i+=channels_) {
            if (remaining_) {
                const double step = 1.0/static_cast<double>(remaining_);
                alpha_ = std::lerp(alpha_,target_alpha_,step);
                gain_ = std::lerp(gain_,target_gain_,step);
                --remaining_;
            }
            for (unsigned c=0; c<channels_; ++c) {
                const float raw = pcm[i+c];
                const double input = std::isfinite(raw) ? std::clamp(static_cast<double>(raw),-1.0,1.0) : 0.0;
                double value = std::lerp(history_[c],input,alpha_);
                // Suppress sub-audible IIR tails and avoid denormal state.
                if (std::abs(value) < 1e-30) value = 0.0;
                history_[c] = value;
                pcm[i+c] = static_cast<float>(value*gain_);
            }
        }
        return true;
    }
};
} // namespace mtb::audio
