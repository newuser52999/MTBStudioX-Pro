#pragma once
// A moving test scene with a known answer, shared by the CPU quality test and
// the DX12 comparison. Coordinates are output pixels.
#include "../Source/Core/lsr_temporal_upscale.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace upscale_scene {
using namespace mtb::lsr::temporal;

enum class Kind { Camera, Object, Lighting };
struct Scene {
    Kind kind{Kind::Camera};
    float vx{0}, vy{0};      // output pixels per frame
    int light_frame{1 << 30}; // Lighting: brightness halves from this frame on
};

inline float texture_value(float x, float y) {
    const auto wave = [&](float a, float fx, float fy) { return a * std::sin(6.2831853f * (fx * x + fy * y)); };
    float v = 0.5f + wave(0.16f, 0.045f, 0.02f) + wave(0.09f, -0.05f, 0.13f) + wave(0.05f, 0.21f, 0.05f) + wave(0.03f, -0.07f, 0.33f);
    const float edge = x * 0.31f + y - 90.f;
    if (edge > 0.f && edge < 40.f) v = v * 0.4f + 0.55f;
    if (std::fmod(std::fabs(x * 0.96f + y * 0.28f), 41.f) < 1.3f) v = 0.05f;
    return v;
}
inline float sample(const Scene& s, float x, float y, int frame, float& depth) {
    const float t = static_cast<float>(frame);
    depth = 10.f;
    if (s.kind == Kind::Object) {
        const float cx = 40.f + t * s.vx;
        if (std::fabs(x - cx) < 16.f && std::fabs(y - 64.f - t * s.vy) < 20.f) {
            depth = 4.f;
            return 0.2f + 0.6f * (std::fmod(std::fabs(x - cx + 100.f), 9.f) < 4.5f ? 1.f : 0.f);
        }
        return texture_value(x, y);
    }
    const float v = texture_value(x + t * s.vx, y + t * s.vy);
    return frame >= s.light_frame ? v * 0.5f : v;
}
inline Rgb colour(float v) { return {v, v * 0.8f, v * 0.6f + 0.1f}; }

struct RenderedFrame {
    int rw, rh, ow, oh;
    std::vector<Rgb> color;
    std::vector<float> depth;
    std::vector<Motion2> motion;
    Jitter2 jitter{};
    RenderedFrame(int rw_, int rh_, int ow_, int oh_)
        : rw(rw_), rh(rh_), ow(ow_), oh(oh_), color(static_cast<std::size_t>(rw_ * rh_)),
          depth(color.size()), motion(color.size()) {}
    void render(const Scene& s, int frame) {
        const float sx = static_cast<float>(ow) / static_cast<float>(rw), sy = static_cast<float>(oh) / static_cast<float>(rh);
        jitter = jitter_offset(static_cast<std::uint64_t>(frame), jitter_phase_count(static_cast<std::uint32_t>(rw), static_cast<std::uint32_t>(ow)));
        for (int y = 0; y < rh; ++y)
            for (int x = 0; x < rw; ++x) {
                const std::size_t i = static_cast<std::size_t>(y * rw + x);
                float d = 0;
                color[i] = colour(sample(s, (static_cast<float>(x) + 0.5f - jitter.x) * sx, (static_cast<float>(y) + 0.5f - jitter.y) * sy, frame, d));
                depth[i] = d;
                if (s.kind == Kind::Object) motion[i] = d < 5.f ? Motion2{-s.vx / sx, -s.vy / sy} : Motion2{};
                else motion[i] = {s.vx / sx, s.vy / sy};
            }
    }
    UpscaleInputs inputs() const {
        UpscaleInputs in{};
        in.render_width = rw; in.render_height = rh; in.output_width = ow; in.output_height = oh;
        in.color = color.data(); in.depth = depth.data(); in.motion = motion.data(); in.jitter = jitter;
        return in;
    }
};
} // namespace upscale_scene

