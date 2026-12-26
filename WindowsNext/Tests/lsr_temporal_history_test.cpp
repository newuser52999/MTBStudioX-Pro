#include "lsr_temporal_comparison.hpp"
// MTB LSR temporal history: convergence, rejection, reset and immutability.
#include "../Source/Core/lsr_temporal_history.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

namespace {
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

using namespace mtb::lsr::temporal;

struct Frame {
    int w, h;
    std::vector<Rgb> color;
    std::vector<float> depth;
    std::vector<Normal3> normal;
    std::vector<Motion2> motion;
    Frame(int w_, int h_, Rgb c = {0.5f, 0.5f, 0.5f}, float d = 10.f)
        : w(w_), h(h_), color(static_cast<std::size_t>(w_ * h_), c), depth(static_cast<std::size_t>(w_ * h_), d),
          normal(static_cast<std::size_t>(w_ * h_)), motion(static_cast<std::size_t>(w_ * h_)) {}
    FrameInputs in(bool cut = false) const {
        FrameInputs f{};
        f.width = w; f.height = h; f.color = color.data(); f.depth = depth.data();
        f.normal = normal.data(); f.motion = motion.data(); f.camera_cut = cut;
        return f;
    }
    std::size_t at(int x, int y) const { return static_cast<std::size_t>(y * w + x); }
};

bool near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

// Small deterministic noise in [-0.25, 0.25].
float noise(std::uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return (static_cast<float>(s >> 8) / 16777216.f - 0.5f) * 0.5f;
}

void static_scene_converges_and_reduces_noise() {
    TemporalHistory th;
    Settings s{}; s.neighborhood_clamp = false; s.min_alpha = 0.05f; s.max_history = 32;
    Frame f(8, 8);
    std::uint32_t seed = 7;
    double raw_var = 0, out_var = 0, out_mean = 0;
    int samples = 0;
    for (int k = 0; k < 200; ++k) {
        for (auto& c : f.color) { const float v = 0.5f + noise(seed); c = {v, v, v}; }
        ResolveStats st{};
        CHECK(th.resolve(f.in(), s, &st) == ResolveStatus::Ok);
        if (k == 0) CHECK(st.full_reset && st.accepted == 0);
        if (k > 0) CHECK(!st.full_reset && st.accepted == 64);
        if (k >= 100) {
            for (std::size_t i = 0; i < f.color.size(); ++i) {
                raw_var += (f.color[i].r - 0.5) * (f.color[i].r - 0.5);
                const double o = th.history().color[i].r;
                out_var += (o - 0.5) * (o - 0.5);
                out_mean += o;
                ++samples;
            }
        }
    }
    raw_var /= samples; out_var /= samples; out_mean /= samples;
    CHECK(std::fabs(out_mean - 0.5) < 0.01);
    CHECK(out_var < raw_var * 0.1); // alpha 1/33 -> roughly 1/65 of the variance
    for (auto l : th.history().length) CHECK(l == 32);
}

void first_frame_and_camera_cut_restart_exactly() {
    TemporalHistory th; Settings s{};
    Frame a(4, 4, {1, 1, 1});
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b(4, 4, {0.2f, 0.3f, 0.4f});
    ResolveStats st{};
    CHECK(th.resolve(b.in(true), s, &st) == ResolveStatus::Ok);
    CHECK(st.full_reset);
    for (std::size_t i = 0; i < b.color.size(); ++i) {
        CHECK(near(th.history().color[i].r, 0.2f) && near(th.history().color[i].b, 0.4f));
        CHECK(th.history().length[i] == 1);
    }
    th.invalidate();
    CHECK(!th.has_history());
    CHECK(th.resolve(a.in(), s, &st) == ResolveStatus::Ok && st.full_reset);
}

void size_change_restarts() {
    TemporalHistory th; Settings s{};
    Frame a(4, 4, {1, 1, 1});
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b(6, 3, {0, 0, 0});
    ResolveStats st{};
    CHECK(th.resolve(b.in(), s, &st) == ResolveStatus::Ok && st.full_reset);
    CHECK(th.history().width == 6 && th.history().height == 3 && th.history().color.size() == 18);
    for (const auto& c : th.history().color) CHECK(c.r == 0.f);
}

void offscreen_reprojection_restarts_pixel() {
    TemporalHistory th; Settings s{}; s.neighborhood_clamp = false;
    Frame a(4, 4, {1, 1, 1});
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b(4, 4, {0, 0, 0});
    b.motion[b.at(0, 0)] = {-1.f, 0.f};          // left of the screen
    b.motion[b.at(3, 3)] = {0.f, 0.6f};          // 3.5 + 0.6 is past the bottom
    b.motion[b.at(1, 1)] = {std::numeric_limits<float>::quiet_NaN(), 0.f};
    b.motion[b.at(3, 1)] = {0.6f, 0.f};          // 3.5 + 0.6 is past the right edge
    ResolveStats st{};
    CHECK(th.resolve(b.in(), s, &st) == ResolveStatus::Ok);
    CHECK(st.rejected_offscreen == 4 && st.accepted == 12);
    CHECK(th.history().color[b.at(3, 1)].r == 0.f);
    CHECK(th.history().color[b.at(0, 0)].r == 0.f && th.history().length[b.at(0, 0)] == 1);
    CHECK(th.history().color[b.at(3, 3)].r == 0.f);
    CHECK(th.history().color[b.at(1, 1)].r == 0.f);
    CHECK(th.history().color[b.at(2, 2)].r > 0.4f); // accepted, blends from history 1 toward 0
}

void disocclusion_by_depth_and_normal_mismatch_reject() {
    TemporalHistory th; Settings s{}; s.neighborhood_clamp = false;
    Frame a(4, 4, {1, 1, 1}, 10.f);
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b(4, 4, {0, 0, 0}, 10.f);
    b.depth[b.at(1, 2)] = 2.f;                       // foreground object appeared
    b.normal[b.at(2, 1)] = {0.f, 1.f, 0.f};          // surface turned 90 degrees
    b.depth[b.at(3, 0)] = 10.4f;                     // within 5 %: accepted
    ResolveStats st{};
    CHECK(th.resolve(b.in(), s, &st) == ResolveStatus::Ok);
    CHECK(st.rejected_depth == 1 && st.rejected_normal == 1 && st.accepted == 14);
    CHECK(th.history().color[b.at(1, 2)].r == 0.f && th.history().length[b.at(1, 2)] == 1);
    CHECK(th.history().color[b.at(2, 1)].r == 0.f);
    CHECK(th.history().color[b.at(3, 0)].r > 0.4f);

    // With the renderer's reprojected depth, a moving camera is not a disocclusion.
    TemporalHistory th2;
    CHECK(th2.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame c(4, 4, {0, 0, 0}, 8.f);                   // camera moved 2 units closer
    std::vector<float> was(16, 10.f);
    auto in = c.in(); in.reprojected_depth = was.data();
    CHECK(th2.resolve(in, s, &st) == ResolveStatus::Ok && st.accepted == 16 && st.rejected_depth == 0);
    TemporalHistory th3;
    CHECK(th3.resolve(a.in(), s) == ResolveStatus::Ok);
    CHECK(th3.resolve(c.in(), s, &st) == ResolveStatus::Ok && st.rejected_depth == 16);
}

void bilinear_uses_only_matching_taps() {
    // Half the taps are background at another depth; history must come only
    // from the matching foreground taps, not a blend with the background.
    TemporalHistory th; Settings s{}; s.neighborhood_clamp = false; s.min_alpha = 0.5f;
    Frame a(4, 4, {0, 0, 0}, 50.f);
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 2; ++x) { a.color[a.at(x, y)] = {1, 1, 1}; a.depth[a.at(x, y)] = 5.f; }
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b(4, 4, {1, 1, 1}, 5.f);
    b.motion[b.at(1, 1)] = {0.5f, 0.f};              // halfway between x=1 (fg) and x=2 (bg)
    CHECK(th.resolve(b.in(), s) == ResolveStatus::Ok);
    CHECK(near(th.history().color[b.at(1, 1)].r, 1.f));
}

void subpixel_motion_keeps_constant_image_constant() {
    TemporalHistory th; Settings s{};
    Frame a(6, 6, {0.25f, 0.5f, 0.75f});
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b = a;
    for (auto& m : b.motion) m = {0.37f, -0.21f};
    for (int k = 0; k < 5; ++k) CHECK(th.resolve(b.in(), s) == ResolveStatus::Ok);
    for (const auto& c : th.history().color) CHECK(near(c.r, 0.25f) && near(c.g, 0.5f) && near(c.b, 0.75f));
}

void neighbourhood_clamp_bounds_ghosting() {
    Settings on{}; Settings off{}; off.neighborhood_clamp = false;
    TemporalHistory a, b;
    Frame bright(4, 4, {1, 1, 1});
    for (int k = 0; k < 20; ++k) { CHECK(a.resolve(bright.in(), on) == ResolveStatus::Ok); CHECK(b.resolve(bright.in(), off) == ResolveStatus::Ok); }
    Frame dark(4, 4, {0, 0, 0});
    CHECK(a.resolve(dark.in(), on) == ResolveStatus::Ok);
    CHECK(b.resolve(dark.in(), off) == ResolveStatus::Ok);
    CHECK(a.history().color[5].r == 0.f);   // history clamped into the current box
    CHECK(b.history().color[5].r > 0.85f);  // unclamped history ghosts
}

void invalid_input_never_enters_history() {
    TemporalHistory th; Settings s{};
    Frame a(4, 4, {0.5f, 0.5f, 0.5f});
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    Frame b = a;
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    b.color[b.at(1, 1)] = {nan, 0, 0};
    b.color[b.at(2, 2)] = {inf, inf, inf};
    b.depth[b.at(0, 3)] = -1.f;
    ResolveStats st{};
    CHECK(th.resolve(b.in(), s, &st) == ResolveStatus::Ok);
    CHECK(st.invalid_input == 3);
    for (const auto& c : th.history().color) CHECK(finite(c));
    CHECK(th.history().length[b.at(1, 1)] == 0);
    // Next frame: those pixels have no history and restart from the new sample.
    CHECK(th.resolve(a.in(), s, &st) == ResolveStatus::Ok);
    for (const auto& c : th.history().color) CHECK(finite(c) && near(c.r, 0.5f));
    CHECK(th.history().length[a.at(1, 1)] == 1);

    // A tap with no history must not pull a valid neighbour's history away.
    TemporalHistory t2; Settings ns{}; ns.neighborhood_clamp = false;
    Frame one(4, 4, {1, 1, 1});
    CHECK(t2.resolve(one.in(), ns) == ResolveStatus::Ok);
    Frame holed = one; holed.color[holed.at(2, 1)] = {nan, nan, nan};
    CHECK(t2.resolve(holed.in(), ns) == ResolveStatus::Ok);     // (2,1) now has no history
    Frame zero(4, 4, {0, 0, 0});
    zero.motion[zero.at(1, 1)] = {0.5f, 0.f};                    // between (1,1) and (2,1)
    CHECK(t2.resolve(zero.in(), ns, &st) == ResolveStatus::Ok);
    CHECK(th.history().length.size() == 16);
    CHECK(t2.history().color[zero.at(1, 1)].r > 0.5f);           // from (1,1)'s history only
}

void published_frame_is_immutable_and_aliasing_is_refused() {
    TemporalHistory th; Settings s{};
    Frame a(4, 4, {0.5f, 0.5f, 0.5f});
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    const auto* published = th.history().color.data();
    const Rgb before = th.history().color[3];
    // Feeding the history back as input would read and write the same memory.
    auto in = a.in();
    in.color = th.history().color.data();
    CHECK(th.resolve(in, s) == ResolveStatus::AliasedInputs);
    CHECK(th.history().color.data() == published && th.history().color[3].r == before.r);
    in = a.in(); in.depth = th.history().depth.data();
    CHECK(th.resolve(in, s) == ResolveStatus::AliasedInputs);
    // A refused resolve publishes nothing new.
    CHECK(th.history().color.data() == published);
    // A good resolve publishes a different buffer.
    CHECK(th.resolve(a.in(), s) == ResolveStatus::Ok);
    CHECK(th.history().color.data() != published);
}

void refuses_bad_settings_and_inputs() {
    TemporalHistory th;
    Frame a(2, 2);
    Settings s{};
    s.min_alpha = 0.f; CHECK(th.resolve(a.in(), s) == ResolveStatus::InvalidSettings);
    s = {}; s.min_alpha = std::numeric_limits<float>::quiet_NaN(); CHECK(th.resolve(a.in(), s) == ResolveStatus::InvalidSettings);
    s = {}; s.max_history = 0; CHECK(th.resolve(a.in(), s) == ResolveStatus::InvalidSettings);
    s = {}; s.depth_tolerance = -0.1f; CHECK(th.resolve(a.in(), s) == ResolveStatus::InvalidSettings);
    s = {}; s.normal_min_cos = 1.5f; CHECK(th.resolve(a.in(), s) == ResolveStatus::InvalidSettings);
    s = {};
    auto in = a.in(); in.motion = nullptr; CHECK(th.resolve(in, s) == ResolveStatus::InvalidInputs);
    in = a.in(); in.width = 0; CHECK(th.resolve(in, s) == ResolveStatus::InvalidInputs);
    CHECK(!th.has_history());
}

void history_length_caps_alpha_floor() {
    TemporalHistory th; Settings s{}; s.max_history = 4; s.min_alpha = 0.01f; s.neighborhood_clamp = false;
    Frame one(2, 2, {1, 1, 1});
    for (int k = 0; k < 10; ++k) CHECK(th.resolve(one.in(), s) == ResolveStatus::Ok);
    CHECK(th.history().length[0] == 4);
    Frame zero(2, 2, {0, 0, 0});
    CHECK(th.resolve(zero.in(), s) == ResolveStatus::Ok);
    CHECK(near(th.history().color[0].r, 0.8f)); // alpha = 1/(4+1)
}

} // namespace

int main() {
    static_scene_converges_and_reduces_noise();
    first_frame_and_camera_cut_restart_exactly();
    size_change_restarts();
    offscreen_reprojection_restarts_pixel();
    disocclusion_by_depth_and_normal_mismatch_reject();
    bilinear_uses_only_matching_taps();
    subpixel_motion_keeps_constant_image_constant();
    neighbourhood_clamp_bounds_ghosting();
    invalid_input_never_enters_history();
    published_frame_is_immutable_and_aliasing_is_refused();
    refuses_bad_settings_and_inputs();
    history_length_caps_alpha_floor();
    std::printf("lsr_temporal_history_test: %d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? mtb_cpu_comparison::run() : 1;
}
