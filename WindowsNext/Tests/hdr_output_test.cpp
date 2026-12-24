// HDR10 output encode: PQ curve, primaries, roll-off and linear HUD composition.
#include "../Source/Core/hdr_output.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace {
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace mtb::hdr;
bool near(double a, double b, double eps) { return std::fabs(a - b) <= eps; }

void pq_reference_values_and_round_trip() {
    CHECK(near(pq_encode(10000.0), 1.0, 1e-12));
    CHECK(pq_encode(0.0) == 0.0 && pq_encode(-5.0) == 0.0);
    CHECK(pq_encode(std::numeric_limits<double>::quiet_NaN()) == 0.0);
    CHECK(near(pq_encode(100.0), 0.508078, 1e-5));   // ST 2084 reference
    CHECK(near(pq_encode(1000.0), 0.751827, 1e-5));
    CHECK(near(pq_encode(203.0), 0.580690, 1e-5));   // BT.2408 reference white
    CHECK(pq_encode(20000.0) == pq_encode(10000.0));
    double prev = -1;
    for (double n = 0.001; n <= 10000.0; n *= 1.07) {
        const double e = pq_encode(n);
        CHECK(e > prev); prev = e;
        CHECK(near(pq_decode(e), n, n * 1e-6 + 1e-9));
    }
    CHECK(pq_decode(1.0) > 9999.99 && pq_decode(0.0) == 0.0 && pq_decode(2.0) == pq_decode(1.0));
}

void primaries_keep_white_and_are_positive() {
    const Rgb w = rec709_to_rec2020({1, 1, 1});
    CHECK(near(w.r, 1, 1e-5) && near(w.g, 1, 1e-5) && near(w.b, 1, 1e-5));
    const Rgb r = rec709_to_rec2020({1, 0, 0});
    CHECK(r.r > 0.6f && r.g > 0 && r.b > 0); // 709 red sits inside 2020
}

void roll_off_properties() {
    const double peak = 1000, knee = 0.75;
    CHECK(roll_off(500, peak, knee) == 500 && roll_off(750, peak, knee) == 750);
    double prev = 0;
    for (double n = 1; n < 1e7; n *= 1.3) {
        const double v = roll_off(n, peak, knee);
        CHECK(v >= prev && v < peak); prev = v;
    }
    // Slope 1 at the knee: no visible kink.
    CHECK(near((roll_off(750.01, peak, knee) - 750) / 0.01, 1.0, 1e-3));
    CHECK(roll_off(std::numeric_limits<double>::max(), peak, knee) <= peak);
}

void scene_maps_paper_white_and_rolls_off_highlights() {
    OutputSettings s{};
    const Rgb pw = encode_pixel({1, 1, 1}, {}, s);
    CHECK(near(pw.r, pq_encode(200), 1e-5) && near(pw.g, pq_encode(200), 1e-5));
    const Rgb hot = encode_pixel({100, 100, 100}, {}, s);   // 20000 nits in
    CHECK(hot.r < pq_encode(1000) + 1e-6 && hot.r > pq_encode(900));
    const Rgb inf = encode_pixel({std::numeric_limits<float>::infinity(), 0, 0}, {}, s);
    CHECK(std::isfinite(inf.r) && inf.r <= pq_encode(1000) + 1e-6);
    const Rgb bad = encode_pixel({std::numeric_limits<float>::quiet_NaN(), -1, 0}, {}, s);
    CHECK(bad.r == 0 && bad.g == 0 && bad.b == 0);
    // Hue kept: a saturated highlight scales all channels by the same factor.
    const Rgb a = encode_pixel({50, 25, 0}, {}, s);
    const double ra = pq_decode(a.r), ga = pq_decode(a.g);
    const Rgb lin = rec709_to_rec2020({1.0f, 0.5f, 0.f});
    CHECK(near(ra / ga, static_cast<double>(lin.r) / lin.g, 1e-3));
}

void hud_is_composited_in_linear_light_before_pq() {
    OutputSettings s{};
    // 50 % white HUD over black: half the HUD nits in linear light.
    const Rgb half = encode_pixel({0, 0, 0}, {0.5f, 0.5f, 0.5f, 0.5f}, s);
    CHECK(near(half.g, pq_encode(100), 1e-5));
    const double pq_domain_blend = 0.5 * pq_encode(200);    // the wrong order
    CHECK(std::fabs(half.g - pq_domain_blend) > 0.2);
    // Opaque HUD ignores the scene and its roll-off.
    const Rgb over = encode_pixel({1000, 1000, 1000}, {1, 1, 1, 1}, s);
    CHECK(near(over.r, pq_encode(200), 1e-5) && near(over.b, pq_encode(200), 1e-5));
    // HUD brighter than the display is clamped to the peak.
    OutputSettings bright = s; bright.hud_nits = 4000;
    const Rgb clip = encode_pixel({0, 0, 0}, {1, 1, 1, 1}, bright);
    CHECK(near(clip.r, pq_encode(1000), 1e-6));
    // Bad alpha never brightens.
    const Rgb na = encode_pixel({1, 1, 1}, {0, 0, 0, std::numeric_limits<float>::quiet_NaN()}, s);
    CHECK(near(na.r, pq_encode(200), 1e-5));
}

void ten_bit_codes() {
    CHECK(to_10bit(0.f) == 0 && to_10bit(1.f) == 1023 && to_10bit(2.f) == 1023);
    CHECK(to_10bit(-1.f) == 0 && to_10bit(std::numeric_limits<float>::quiet_NaN()) == 0);
    CHECK(to_10bit(static_cast<float>(pq_encode(100))) == 520);
}

void frame_requires_full_resolution_hud() {
    OutputSettings s{};
    std::vector<Rgb> scene(4 * 2, Rgb{1, 1, 1}), out;
    std::vector<Rgba> hud(4 * 2);
    CHECK(encode_frame(4, 2, scene, hud, s, out) == EncodeStatus::Ok && out.size() == 8);
    CHECK(encode_frame(4, 2, scene, {}, s, out) == EncodeStatus::Ok);
    std::vector<Rgba> small(2 * 1);
    out.clear();
    CHECK(encode_frame(4, 2, scene, small, s, out) == EncodeStatus::SizeMismatch && out.empty());
    CHECK(encode_frame(2, 2, scene, {}, s, out) == EncodeStatus::SizeMismatch);
    CHECK(encode_frame(0, 2, scene, {}, s, out) == EncodeStatus::InvalidSize);
    OutputSettings b = s; b.display_peak_nits = 0; CHECK(encode_frame(4, 2, scene, {}, b, out) == EncodeStatus::InvalidSettings);
    b = s; b.knee = 1; CHECK(encode_frame(4, 2, scene, {}, b, out) == EncodeStatus::InvalidSettings);
    b = s; b.paper_white_nits = std::numeric_limits<float>::quiet_NaN(); CHECK(encode_frame(4, 2, scene, {}, b, out) == EncodeStatus::InvalidSettings);
    b = s; b.display_peak_nits = 20000; CHECK(encode_frame(4, 2, scene, {}, b, out) == EncodeStatus::InvalidSettings);
}
} // namespace

int main() {
    pq_reference_values_and_round_trip();
    primaries_keep_white_and_are_positive();
    roll_off_properties();
    scene_maps_paper_white_and_rolls_off_highlights();
    hud_is_composited_in_linear_light_before_pq();
    ten_bit_codes();
    frame_requires_full_resolution_hud();
    std::printf("hdr_output_test: %d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
