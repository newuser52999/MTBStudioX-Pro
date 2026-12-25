#pragma once
// MTB LSR temporal upscaler (CPU reference): measured image quality against a
// supersampled ground truth and a bilinear upscale of the same frame, plus
// rejection, reset and input rules. No GPU and no performance claim.
#include "lsr_temporal_upscale_scene.hpp"
#include "../Source/Core/preview_motion.hpp"

#include <cstdio>
#include <limits>

namespace mtb_cpu_comparison {
namespace {
using namespace upscale_scene;
int failures = 0, checks = 0;
#define UPSCALE_CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Quality { double bilinear{0}, temporal{0}; }; // PSNR, dB

float bilinear(const RenderedFrame& f, int x, int y) {
    const auto place = [](int i, int out, int in, float jitter) {
        return std::clamp((static_cast<float>(i) + 0.5f) * static_cast<float>(in) / static_cast<float>(out) + jitter - 0.5f,
                          0.f, static_cast<float>(in) - 1.001f);
    };
    const float px = place(x, f.ow, f.rw, f.jitter.x), py = place(y, f.oh, f.rh, f.jitter.y);
    const int ix = static_cast<int>(px), iy = static_cast<int>(py);
    const float tx = px - static_cast<float>(ix), ty = py - static_cast<float>(iy);
    const auto at = [&](int a, int b) { return f.color[static_cast<std::size_t>(b * f.rw + a)].r; };
    return (at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx) * (1 - ty) + (at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx) * ty;
}
Quality measure(const Scene& s, int rw, int rh, int frames, bool hdr = false) {
    constexpr int ow = 160, oh = 112, border = 8;
    RenderedFrame f(rw, rh, ow, oh);
    TemporalUpscaler up;
    UpscaleSettings settings{};
    settings.hdr = hdr;
    std::vector<Rgb> out;
    for (int k = 0; k < frames; ++k) {
        f.render(s, k);
        UPSCALE_CHECK(up.upscale(f.inputs(), settings, out) == ResolveStatus::Ok);
    }
    double eb = 0, et = 0;
    int n = 0;
    for (int y = border; y < oh - border; ++y)
        for (int x = border; x < ow - border; ++x) {
            float truth = 0, d = 0;
            for (int a = 0; a < 16; ++a)
                truth += sample(s, static_cast<float>(x) + (static_cast<float>(a % 4) + 0.5f) / 4.f,
                                static_cast<float>(y) + (static_cast<float>(a / 4) + 0.5f) / 4.f, frames - 1, d) / 16.f;
            const double b = bilinear(f, x, y) - truth, t = out[static_cast<std::size_t>(y * ow + x)].r - truth;
            eb += b * b; et += t * t; ++n;
        }
    return {-10 * std::log10(eb / n), -10 * std::log10(et / n)};
}

void quality_beats_bilinear() {
    struct Case { const char* name; Scene scene; int frames; double min_gain; };
    const Case cases[] = {
        {"still", {Kind::Camera, 0, 0}, 40, 7.5},
        {"slow pan", {Kind::Camera, 0.3f, 0.1f}, 40, 1.5},
        {"pan", {Kind::Camera, 1.37f, 0.43f}, 40, 2.0},
        {"fast pan", {Kind::Camera, 6.3f, 2.6f}, 40, 2.0},
        {"moving object", {Kind::Object, 2.1f, 0.3f}, 40, 4.0},
        {"3 frames after light halves", {Kind::Lighting, 0, 0, 40}, 43, 1.5},
        {"8 frames after light halves", {Kind::Lighting, 0, 0, 40}, 48, 5.0},
    };
    const struct { const char* name; int rw, rh; } modes[] = {{"1.5x", 107, 75}, {"2.0x", 80, 56}, {"3.0x", 53, 37}};
    for (const auto& m : modes)
        for (const auto& c : cases) {
            const Quality q = measure(c.scene, m.rw, m.rh, c.frames);
            std::printf("%s %-28s bilinear %5.2f dB, temporal %5.2f dB\n", m.name, c.name, q.bilinear, q.temporal);
            UPSCALE_CHECK(q.temporal > q.bilinear + c.min_gain);
        }
    const Quality hdr = measure({Kind::Camera, 0, 0}, 80, 56, 40, true);
    UPSCALE_CHECK(hdr.temporal > hdr.bilinear + 4.0);
}

struct Flat {
    int w = 16, h = 16, ow = 32, oh = 32;
    std::vector<Rgb> color = std::vector<Rgb>(256, Rgb{0.5f, 0.5f, 0.5f});
    std::vector<float> depth = std::vector<float>(256, 10.f);
    std::vector<Motion2> motion = std::vector<Motion2>(256);
    UpscaleInputs in() const {
        UpscaleInputs i{};
        i.render_width = w; i.render_height = h; i.output_width = ow; i.output_height = oh;
        i.color = color.data(); i.depth = depth.data(); i.motion = motion.data();
        return i;
    }
};

void flat_colour_is_exact_and_accumulates() {
    Flat f; TemporalUpscaler up; std::vector<Rgb> out; UpscaleStats st;
    UPSCALE_CHECK(up.upscale(f.in(), {}, out, &st) == ResolveStatus::Ok);
    UPSCALE_CHECK(st.full_reset && st.accumulated == 0);
    const float first = up.weight_at(16, 16);
    for (int k = 0; k < 200; ++k) UPSCALE_CHECK(up.upscale(f.in(), {}, out, &st) == ResolveStatus::Ok);
    UPSCALE_CHECK(!st.full_reset && st.accumulated == 32u * 32u);
    UPSCALE_CHECK(up.weight_at(16, 16) > first && up.weight_at(16, 16) <= UpscaleSettings{}.max_weight_static);
    for (const auto& c : out) UPSCALE_CHECK(std::fabs(c.r - 0.5f) < 1e-4f && std::fabs(c.g - 0.5f) < 1e-4f && std::fabs(c.b - 0.5f) < 1e-4f);
}
void disocclusion_restarts() {
    Flat f; TemporalUpscaler up; std::vector<Rgb> out; UpscaleStats st;
    // A near white block covers the left half, then leaves.
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 8; ++x) {
        f.depth[static_cast<std::size_t>(y * 16 + x)] = 2.f;
        f.color[static_cast<std::size_t>(y * 16 + x)] = {1, 1, 1};
    }
    for (int k = 0; k < 20; ++k) UPSCALE_CHECK(up.upscale(f.in(), {}, out) == ResolveStatus::Ok);
    f.depth.assign(256, 10.f);
    f.color.assign(256, {0.1f, 0.1f, 0.1f});
    UPSCALE_CHECK(up.upscale(f.in(), {}, out, &st) == ResolveStatus::Ok);
    UPSCALE_CHECK(st.rejected_depth > 32u * 12u);
    UPSCALE_CHECK(std::fabs(out[16 * 32 + 4].r - 0.1f) < 1e-4f); // no white ghost
}
void offscreen_reset_and_size_change() {
    Flat f; TemporalUpscaler up; std::vector<Rgb> out; UpscaleStats st;
    UPSCALE_CHECK(up.upscale(f.in(), {}, out) == ResolveStatus::Ok);
    f.motion.assign(256, {100.f, 0.f});
    UPSCALE_CHECK(up.upscale(f.in(), {}, out, &st) == ResolveStatus::Ok && st.rejected_offscreen == 32u * 32u);
    f.motion.assign(256, {std::numeric_limits<float>::quiet_NaN(), 0.f});
    UPSCALE_CHECK(up.upscale(f.in(), {}, out, &st) == ResolveStatus::Ok && st.rejected_offscreen == 32u * 32u);
    f.motion.assign(256, {});
    auto cut = f.in(); cut.reset = true;
    UPSCALE_CHECK(up.upscale(cut, {}, out, &st) == ResolveStatus::Ok && st.full_reset);
    auto resized = f.in(); resized.output_width = 24;
    UPSCALE_CHECK(up.upscale(resized, {}, out, &st) == ResolveStatus::Ok && st.full_reset && out.size() == 24u * 32u);
    // A render-size change alone (dynamic resolution) keeps history.
    auto smaller = resized; smaller.render_width = 12;
    UPSCALE_CHECK(up.upscale(smaller, {}, out, &st) == ResolveStatus::Ok && !st.full_reset && st.accumulated > 0);
}
void reactive_ignores_history() {
    Flat f; TemporalUpscaler up; std::vector<Rgb> out;
    for (int k = 0; k < 20; ++k) UPSCALE_CHECK(up.upscale(f.in(), {}, out) == ResolveStatus::Ok);
    const std::vector<float> mask(256, 1.f);
    auto in = f.in(); in.reactive = mask.data();
    UPSCALE_CHECK(up.upscale(in, {}, out) == ResolveStatus::Ok);
    UPSCALE_CHECK(up.weight_at(16, 16) <= 1.f);
}
void bad_pixels_never_spread() {
    Flat f; TemporalUpscaler up; std::vector<Rgb> out; UpscaleStats st;
    f.color[100] = {std::numeric_limits<float>::quiet_NaN(), 0, 0};
    f.depth[37] = std::numeric_limits<float>::infinity();
    for (int k = 0; k < 5; ++k) UPSCALE_CHECK(up.upscale(f.in(), {}, out) == ResolveStatus::Ok);
    for (const auto& c : out) UPSCALE_CHECK(finite(c));
    // A frame with nothing usable keeps the history image.
    f.color.assign(256, {std::numeric_limits<float>::infinity(), 0, 0});
    UPSCALE_CHECK(up.upscale(f.in(), {}, out, &st) == ResolveStatus::Ok && st.invalid_input == 32u * 32u);
    UPSCALE_CHECK(std::fabs(out[16 * 32 + 16].r - 0.5f) < 1e-3f);
}
void refuses_bad_input() {
    Flat f; TemporalUpscaler up; std::vector<Rgb> out;
    auto in = f.in(); in.color = nullptr;
    UPSCALE_CHECK(up.upscale(in, {}, out) == ResolveStatus::InvalidInputs);
    in = f.in(); in.output_width = 8; // smaller than the render size
    UPSCALE_CHECK(up.upscale(in, {}, out) == ResolveStatus::InvalidInputs);
    in = f.in(); in.jitter = {0.75f, 0.f};
    UPSCALE_CHECK(up.upscale(in, {}, out) == ResolveStatus::InvalidInputs);
    UpscaleSettings s{}; s.gamma_static = 0.f;
    UPSCALE_CHECK(up.upscale(f.in(), s, out) == ResolveStatus::InvalidSettings);
    UPSCALE_CHECK(up.upscale(f.in(), {}, f.color) == ResolveStatus::AliasedInputs);
    UPSCALE_CHECK(!up.has_history());
}
void jitter_sequence() {
    UPSCALE_CHECK(jitter_phase_count(1920, 1920) == 8 && jitter_phase_count(1280, 1920) == 18);
    UPSCALE_CHECK(jitter_phase_count(960, 1920) == 32 && jitter_phase_count(640, 1920) == 72);
    UPSCALE_CHECK(std::fabs(texture_mip_bias(960, 1920) + 2.f) < 1e-6f);
    double mx = 0, my = 0;
    for (std::uint32_t i = 0; i < 32; ++i) {
        const auto j = jitter_offset(i, 32);
        UPSCALE_CHECK(valid_jitter(j));
        mx += j.x; my += j.y;
    }
    UPSCALE_CHECK(std::fabs(mx / 32) < 0.03 && std::fabs(my / 32) < 0.03);
    UPSCALE_CHECK(jitter_offset(32, 32).x == jitter_offset(0, 32).x);
}
} // namespace

// History is rejected only where the surface turned away, and only with normals.
void turned_surfaces_restart() {
    constexpr int rw = 32, rh = 24, ow = 64, oh = 48;
    std::vector<Rgb> color(rw * rh, Rgb{0.4f, 0.5f, 0.6f}), normal(rw * rh, Rgb{0, 0, 1}), out;
    std::vector<float> depth(rw * rh, 10.f);
    std::vector<Motion2> motion(rw * rh);
    TemporalUpscaler up;
    UpscaleInputs in{};
    in.render_width = rw; in.render_height = rh; in.output_width = ow; in.output_height = oh;
    in.color = color.data(); in.depth = depth.data(); in.motion = motion.data(); in.normal = normal.data();
    UpscaleStats st{};
    const auto run = [&] { return up.upscale(in, {}, out, &st) == ResolveStatus::Ok; };
    UPSCALE_CHECK(run() && run() && st.rejected_normal == 0);
    for (int y = 0; y < rh; ++y)
        for (int x = 0; x < rw / 2; ++x) normal[static_cast<std::size_t>(y * rw + x)] = {1, 0, 0};
    UPSCALE_CHECK(run());
    UPSCALE_CHECK(st.rejected_normal > 0 && st.rejected_normal < static_cast<std::size_t>(ow * oh));
    UPSCALE_CHECK(up.weight_at(4, 24) < 0.25f && up.weight_at(60, 24) > 0.6f);
    UPSCALE_CHECK(run() && st.rejected_normal == 0);
    for (auto& n : normal) n = {0, 0, 0};
    UPSCALE_CHECK(run() && run() && st.rejected_normal == 0);
}

// A flat HDR frame stays exact at any exposure, including across a change.
void exposure_does_not_change_brightness() {
    constexpr int rw = 16, rh = 12;
    std::vector<Rgb> color(rw * rh, Rgb{3.f, 1.5f, 0.75f}), out;
    std::vector<float> depth(rw * rh, 10.f);
    std::vector<Motion2> motion(rw * rh);
    TemporalUpscaler up;
    UpscaleInputs in{};
    in.render_width = rw; in.render_height = rh; in.output_width = 32; in.output_height = 24;
    in.color = color.data(); in.depth = depth.data(); in.motion = motion.data();
    UpscaleSettings s{};
    s.hdr = true;
    double worst = 0;
    for (const float e : {1.f, 1.f, 0.25f, 0.25f, 8.f, 8.f, 1.f}) {
        s.exposure = e;
        UpscaleStats st{};
        UPSCALE_CHECK(up.upscale(in, s, out, &st) == ResolveStatus::Ok);
        for (const auto& c : out)
            worst = std::max({worst, std::fabs(c.r - 3.0) / 3.0, std::fabs(c.g - 1.5) / 1.5, std::fabs(c.b - 0.75) / 0.75});
    }
    UPSCALE_CHECK(up.weight_at(16, 12) > 1.5f); // 7 frames of 0.223, nothing dropped
    std::printf("exposure worst relative error %.3g\n", worst);
    UPSCALE_CHECK(worst < 1e-4);
    s.exposure = 0.f;
    UPSCALE_CHECK(up.upscale(in, s, out) == ResolveStatus::InvalidSettings);
}

inline int run() {
    {
        struct V {float x,y,u,v;};
        V a[6]{}, b[6]{};
        for (auto& v:b) {v.x=-.25f;v.y=.5f;}
        auto m=mtb::graphics::preview_motion(a,b,640,360);
        UPSCALE_CHECK(m.x==-80.f && m.y==-90.f && !m.reactive);
        UPSCALE_CHECK(mtb::graphics::preview_motion<V>(a,nullptr,640,360).reactive==1.f);
        b[1].u=.25f;
        UPSCALE_CHECK(mtb::graphics::preview_motion(a,b,640,360).reactive==1.f);
        b[1].u=0;b[2].x=0;
        UPSCALE_CHECK(mtb::graphics::preview_motion(a,b,640,360).reactive==1.f);
        b[2].x=std::numeric_limits<float>::quiet_NaN();
        UPSCALE_CHECK(mtb::graphics::preview_motion(a,b,640,360).reactive==1.f);
    }
    turned_surfaces_restart();
    exposure_does_not_change_brightness();
    quality_beats_bilinear();
    flat_colour_is_exact_and_accumulates();
    disocclusion_restarts();
    offscreen_reset_and_size_change();
    reactive_ignores_history();
    bad_pixels_never_spread();
    refuses_bad_input();
    jitter_sequence();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
#undef UPSCALE_CHECK
}
