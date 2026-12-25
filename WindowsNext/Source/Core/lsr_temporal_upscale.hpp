#pragma once
// MTB LSR temporal upscaler: CPU reference for Shaders/lsr_temporal_upscale.hlsl.
//
// Rebuilds an output-resolution image from jittered, lower-resolution frames.
// This is an analytical upscaler in the same family as FSR 2/3: there is no
// neural network in it, and it contains no Sony (PSSR) or AMD (FSR) code. The
// machine-learning path is FSR 4.x through mtb_fidelityfx_upscaler.*. See
// docs/TEMPORAL_UPSCALING.md.
//
// Per output pixel:
//  1. Current frame: Lanczos-2 over the 3x3 nearest jittered samples, limited
//     to their range. Its weight (confidence) falls with the distance, in
//     output pixels, from the nearest sample, so a sample that lands on this
//     pixel counts most.
//  2. History: reprojected with the motion of the nearest surface in the 3x3
//     block, sampled with Lanczos-3 (6x6) limited to the range of the inner
//     taps. Catmull-Rom loses 2-3 dB here: history is resampled every frame,
//     so a softer kernel compounds.
//  3. Rejection: off screen, or everything there last frame was in front of
//     this surface (disocclusion).
//  4. Rectification: history is clamped in YCoCg to mean +/- gamma * sigma of
//     the current 3x3 block; the more it had to move, the less it weighs.
//     History whose local mean brightness no longer matches is dropped, so a
//     lighting change does not linger inside the box.
//  Optional normals add a second disocclusion test: history is rejected when
//  every previous sample around the point faced another way. With linear HDR,
//  `exposure` scales colour before the tone map and history follows changes.
//  5. Weighted blend; the accumulated weight is stored in history alpha.
//
// Conventions (the same as the FSR API, so one renderer can feed either):
//  * jitter is in render pixels, in [-0.5, 0.5]. The projection is offset by
//    (2*jx/render_width, -2*jy/render_height), so render sample i shows the
//    scene at i + 0.5 - jitter.
//  * motion is current -> previous in render pixels, without jitter.
//  * depth is linear view depth, > 0, larger is farther.
//
// Colour is in a perceptual (SDR) space, or linear HDR with Settings::hdr.
// Not wired into a renderer yet; makes no claim about GPU speed.

#include "lsr_temporal_history.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtb::lsr::temporal {

struct Jitter2 { float x{0}, y{0}; };

// Halton(2,3), centred on zero. Index may be any frame number.
[[nodiscard]] inline float halton(std::uint32_t index, std::uint32_t base) noexcept {
    float f = 1.f, r = 0.f;
    while (index > 0) {
        f /= static_cast<float>(base);
        r += f * static_cast<float>(index % base);
        index /= base;
    }
    return r;
}
// Enough phases for about eight samples per output pixel.
[[nodiscard]] inline std::uint32_t jitter_phase_count(std::uint32_t render_width, std::uint32_t output_width) noexcept {
    if (!render_width || !output_width) return 1;
    const double ratio = (std::max)(1.0, static_cast<double>(output_width) / static_cast<double>(render_width));
    return static_cast<std::uint32_t>((std::min)(4096.0, std::ceil(8.0 * ratio * ratio - 1e-6)));
}
[[nodiscard]] inline Jitter2 jitter_offset(std::uint64_t frame, std::uint32_t phase_count) noexcept {
    const std::uint32_t i = static_cast<std::uint32_t>(frame % (std::max)(1u, phase_count)) + 1u;
    return {halton(i, 2) - 0.5f, halton(i, 3) - 0.5f};
}
// Texture LOD bias that keeps output-resolution texture detail.
[[nodiscard]] inline float texture_mip_bias(std::uint32_t render_width, std::uint32_t output_width) noexcept {
    if (!render_width || !output_width) return 0.f;
    return std::log2(static_cast<float>(render_width) / static_cast<float>(output_width)) - 1.f;
}

struct UpscaleInputs {
    int render_width{0};
    int render_height{0};
    int output_width{0};
    int output_height{0};
    const Rgb* color{nullptr};
    const float* depth{nullptr};
    const Motion2* motion{nullptr};
    // Optional, render resolution, [0, 1]: 1 ignores history (particles, screens).
    const float* reactive{nullptr};
    // Optional, render resolution: unit surface normals (xyz in r, g, b), one
    // space for both frames (world space). Zero or non-finite never rejects.
    const Rgb* normal{nullptr};
    Jitter2 jitter{};
    bool reset{false};
};

struct UpscaleSettings {
    float max_weight_static{24.f};  // history weight cap for a still pixel, >= 1
    float max_weight_moving{4.f};   // and for one moving an output pixel or more
    float gamma_static{2.0f};       // rectification box half-size in sigmas, > 0
    float gamma_moving{1.5f};
    float depth_tolerance{0.05f};   // relative, [0, 1)
    bool hdr{false};                // linear HDR input: blend tone-mapped
    float exposure{1.f};            // HDR only, > 0: applied before the tone map
    float normal_tolerance{0.8f};   // minimum cosine to the previous normal, [-1, 1]
};

[[nodiscard]] inline bool valid_settings(const UpscaleSettings& s) noexcept {
    return std::isfinite(s.max_weight_static) && s.max_weight_static >= 1.f && std::isfinite(s.max_weight_moving) &&
           s.max_weight_moving >= 1.f && std::isfinite(s.gamma_static) && s.gamma_static > 0.f &&
           std::isfinite(s.gamma_moving) && s.gamma_moving > 0.f && std::isfinite(s.depth_tolerance) &&
           s.depth_tolerance >= 0.f && s.depth_tolerance < 1.f && std::isfinite(s.exposure) &&
           s.exposure >= 1.f / 65536.f && s.exposure <= 65536.f && std::isfinite(s.normal_tolerance) &&
           s.normal_tolerance >= -1.f && s.normal_tolerance <= 1.f;
}
// Shared by the CPU reference and the DX12 pass.
[[nodiscard]] inline bool valid_upscale_sizes(int rw, int rh, int ow, int oh) noexcept {
    return rw > 0 && rh > 0 && ow >= rw && oh >= rh && ow <= 16384 && oh <= 16384;
}
[[nodiscard]] inline bool valid_jitter(Jitter2 j) noexcept {
    return std::isfinite(j.x) && std::isfinite(j.y) && std::fabs(j.x) <= 0.5f && std::fabs(j.y) <= 0.5f;
}

struct UpscaleStats {
    std::size_t accumulated{0};
    std::size_t rejected_offscreen{0};
    std::size_t rejected_depth{0};
    std::size_t rejected_normal{0};
    std::size_t no_history{0};      // the history there held no samples
    std::size_t invalid_input{0};   // no usable current sample
    bool full_reset{false};
};

class TemporalUpscaler {
public:
    // Writes output_width * output_height pixels to `out`.
    [[nodiscard]] ResolveStatus upscale(const UpscaleInputs& in, const UpscaleSettings& s, std::vector<Rgb>& out,
                                        UpscaleStats* stats = nullptr) {
        if (!valid_settings(s)) return ResolveStatus::InvalidSettings;
        if (!valid_upscale_sizes(in.render_width, in.render_height, in.output_width, in.output_height) ||
            !in.color || !in.depth || !in.motion || !valid_jitter(in.jitter))
            return ResolveStatus::InvalidInputs;
        if (in.color == out.data() && !out.empty()) return ResolveStatus::AliasedInputs;

        const int rw = in.render_width, rh = in.render_height, ow = in.output_width, oh = in.output_height;
        const std::size_t rn = static_cast<std::size_t>(rw) * static_cast<std::size_t>(rh);
        const std::size_t on = static_cast<std::size_t>(ow) * static_cast<std::size_t>(oh);
        UpscaleStats st{};
        st.full_reset = in.reset || !published_ || width_ != ow || height_ != oh || hdr_ != s.hdr;
        exposure_ratio_ = st.full_reset ? 1.f : s.exposure / prev_exposure_;
        std::vector<Texel> next(on);
        std::vector<Rgb> result(on);
        const float sx = static_cast<float>(rw) / static_cast<float>(ow);
        const float sy = static_cast<float>(rh) / static_cast<float>(oh);

        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
                const std::size_t i = index(x, y, ow);
                const Texel t = resolve(in, s, x, y, sx, sy, st);
                next[i] = t;
                Rgb value = s.hdr ? tone_unmap(t.c) : t.c;
                if (s.hdr) value = {value.r / s.exposure, value.g / s.exposure, value.b / s.exposure};
                result[i] = value;
            }

        history_.swap(next);
        out.swap(result);
        prev_depth_.assign(in.depth, in.depth + rn);
        if (in.normal) prev_normal_.assign(in.normal, in.normal + rn);
        else prev_normal_.clear();
        prev_exposure_ = s.exposure;
        prev_jitter_ = in.jitter;
        prev_rw_ = rw; prev_rh_ = rh;
        width_ = ow; height_ = oh; hdr_ = s.hdr;
        published_ = true;
        if (stats) *stats = st;
        return ResolveStatus::Ok;
    }
    void invalidate() noexcept { published_ = false; }
    [[nodiscard]] bool has_history() const noexcept { return published_; }
    // Accumulated weight at an output pixel (0 = none). For tests and views.
    [[nodiscard]] float weight_at(int x, int y) const noexcept {
        if (!published_ || x < 0 || y < 0 || x >= width_ || y >= height_) return 0.f;
        return history_[index(x, y, width_)].w;
    }

private:
    struct Texel { Rgb c{}; float w{0}; };

    static std::size_t index(int x, int y, int w) noexcept {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
    }
    static float saturate(float v) noexcept { return std::clamp(v, 0.f, 1.f); }
    static float mix(float a, float b, float t) noexcept { return a + (b - a) * t; }
    static Rgb tone_map(Rgb c) noexcept {
        c = {(std::max)(c.r, 0.f), (std::max)(c.g, 0.f), (std::max)(c.b, 0.f)};
        const float k = 1.f / (1.f + (std::max)({c.r, c.g, c.b}));
        return {c.r * k, c.g * k, c.b * k};
    }
    // tone_map(tone_unmap(c) * k), without the division that blows up near 1.
    static Rgb reexpose(Rgb c, float k) noexcept {
        const float d = k / (1.f + (k - 1.f) * saturate((std::max)({c.r, c.g, c.b})));
        return {c.r * d, c.g * d, c.b * d};
    }
    static Rgb tone_unmap(Rgb c) noexcept {
        c = {(std::max)(c.r, 0.f), (std::max)(c.g, 0.f), (std::max)(c.b, 0.f)};
        const float k = 1.f / (std::max)(1.f - (std::max)({c.r, c.g, c.b}), 1.f / 1024.f);
        return {c.r * k, c.g * k, c.b * k};
    }
    static Rgb to_ycocg(Rgb c) noexcept {
        return {0.25f * c.r + 0.5f * c.g + 0.25f * c.b, 0.5f * c.r - 0.5f * c.b, -0.25f * c.r + 0.5f * c.g - 0.25f * c.b};
    }
    static Rgb from_ycocg(Rgb c) noexcept { return {c.r + c.g - c.b, c.r + c.b, c.r - c.g - c.b}; }
    static float lanczos(float x, float radius) noexcept {
        x = std::fabs(x);
        if (x < 1e-4f) return 1.f;
        if (x >= radius) return 0.f;
        const float p = 3.14159265f * x;
        return radius * std::sin(p) * std::sin(p / radius) / (p * p);
    }
    // Keep this in step with main() in Shaders/lsr_temporal_upscale.hlsl.
    Texel resolve(const UpscaleInputs& in, const UpscaleSettings& s, int x, int y, float sx, float sy,
                  UpscaleStats& st) const {
        const int rw = in.render_width, rh = in.render_height;
        // Scene position of this output pixel, in render pixels.
        const float px = (static_cast<float>(x) + 0.5f) * sx, py = (static_cast<float>(y) + 0.5f) * sy;
        const int cx = std::clamp(static_cast<int>(std::floor(px + in.jitter.x)), 0, rw - 1);
        const int cy = std::clamp(static_cast<int>(std::floor(py + in.jitter.y)), 0, rh - 1);

        Rgb sum{}, lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f}, m1{}, m2{};
        float wsum = 0.f, count = 0.f, nearest = 1e30f;
        Motion2 motion{};
        Rgb facing{};
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int qx = cx + dx, qy = cy + dy;
                if (qx < 0 || qy < 0 || qx >= rw || qy >= rh) continue;
                const std::size_t j = index(qx, qy, rw);
                const float d = in.depth[j];
                if (!finite(in.color[j]) || !std::isfinite(d) || d <= 0.f) continue;
                const Rgb raw = in.color[j];
                const Rgb c = s.hdr ? tone_map({raw.r * s.exposure, raw.g * s.exposure, raw.b * s.exposure}) : raw;
                const float w = lanczos(static_cast<float>(qx) + 0.5f - in.jitter.x - px, 2.f) *
                                lanczos(static_cast<float>(qy) + 0.5f - in.jitter.y - py, 2.f);
                sum = {sum.r + w * c.r, sum.g + w * c.g, sum.b + w * c.b};
                wsum += w;
                lo = {(std::min)(lo.r, c.r), (std::min)(lo.g, c.g), (std::min)(lo.b, c.b)};
                hi = {(std::max)(hi.r, c.r), (std::max)(hi.g, c.g), (std::max)(hi.b, c.b)};
                const Rgb v = to_ycocg(c);
                m1 = {m1.r + v.r, m1.g + v.g, m1.b + v.b};
                m2 = {m2.r + v.r * v.r, m2.g + v.g * v.g, m2.b + v.b * v.b};
                count += 1.f;
                if (d < nearest) { nearest = d; motion = in.motion[j]; }
                // The pixel's own surface, not the dilated one: a neighbour's
                // normal would reject history along every crease.
                if (in.normal && dx == 0 && dy == 0) facing = in.normal[j];
            }
        const bool have_current = count > 0.f;
        Rgb cur{};
        float confidence = 0.f;
        if (have_current) {
            const Rgb mean_rgb = from_ycocg({m1.r / count, m1.g / count, m1.b / count});
            cur = std::fabs(wsum) > 1e-3f ? Rgb{sum.r / wsum, sum.g / wsum, sum.b / wsum} : mean_rgb;
            cur = {std::clamp(cur.r, lo.r, hi.r), std::clamp(cur.g, lo.g, hi.g), std::clamp(cur.b, lo.b, hi.b)};
            const float ex = (static_cast<float>(cx) + 0.5f - in.jitter.x - px) / sx;
            const float ey = (static_cast<float>(cy) + 0.5f - in.jitter.y - py) / sy;
            confidence = (std::max)(std::exp(-3.f * (ex * ex + ey * ey)), 0.02f);
        } else {
            ++st.invalid_input;
        }
        const Texel restart{cur, confidence};
        if (st.full_reset) return restart;
        if (!std::isfinite(motion.dx) || !std::isfinite(motion.dy)) { ++st.rejected_offscreen; return restart; }

        const float prx = px + motion.dx, pry = py + motion.dy; // previous scene position, render pixels
        if (prx < 0.f || pry < 0.f || prx >= static_cast<float>(rw) || pry >= static_cast<float>(rh)) {
            ++st.rejected_offscreen; return restart;
        }
        if (have_current && disoccluded(prx * static_cast<float>(prev_rw_) / static_cast<float>(rw),
                                        pry * static_cast<float>(prev_rh_) / static_cast<float>(rh),
                                        nearest * (1.f - s.depth_tolerance))) {
            ++st.rejected_depth; return restart;
        }
        if (have_current && in.normal && !prev_normal_.empty() &&
            turned_away(prx * static_cast<float>(prev_rw_) / static_cast<float>(rw),
                        pry * static_cast<float>(prev_rh_) / static_cast<float>(rh), facing, s.normal_tolerance)) {
            ++st.rejected_normal; return restart;
        }
        Texel hist{};
        float history_luma = 0.f;
        if (!sample_history(prx / sx - 0.5f, pry / sy - 0.5f, hist, history_luma)) { ++st.no_history; return restart; }
        ++st.accumulated;
        if (!have_current) return hist;

        const float mx = motion.dx / sx, my = motion.dy / sy;
        const float moving = saturate(std::sqrt(mx * mx + my * my));
        const float gamma = mix(s.gamma_static, s.gamma_moving, moving);
        const Rgb mean{m1.r / count, m1.g / count, m1.b / count};
        const auto sigma = [&](float sq, float m) { return std::sqrt((std::max)(sq / count - m * m, 0.f)); };
        const Rgb half{gamma * sigma(m2.r, mean.r), gamma * sigma(m2.g, mean.g), gamma * sigma(m2.b, mean.b)};
        const Rgb hy = to_ycocg(hist.c);
        const Rgb cl{std::clamp(hy.r, mean.r - half.r, mean.r + half.r), std::clamp(hy.g, mean.g - half.g, mean.g + half.g),
                     std::clamp(hy.b, mean.b - half.b, mean.b + half.b)};
        const float shift = std::fabs(hy.r - cl.r) + std::fabs(hy.g - cl.g) + std::fabs(hy.b - cl.b);
        float weight = hist.w * saturate(1.f - 6.f * shift);
        const float drift = std::fabs(history_luma - mean.r) / (sigma(m2.r, mean.r) + 0.02f);
        weight *= saturate(1.f - 3.f * (std::max)(drift - 0.7f, 0.f));
        if (in.reactive) {
            const float r = in.reactive[index(cx, cy, rw)];
            weight *= 1.f - (std::isfinite(r) ? saturate(r) : 1.f);
        }
        const float total = weight + confidence, a = confidence / total;
        const Rgb h = from_ycocg(cl);
        const float cap = mix(s.max_weight_static, s.max_weight_moving, moving);
        return {{mix(h.r, cur.r, a), mix(h.g, cur.g, a), mix(h.b, cur.b, a)}, (std::min)(total, cap)};
    }

    // True when every surface around this point last frame was nearer than
    // `limit`: whatever is there now was hidden.
    bool disoccluded(float prx, float pry, float limit) const noexcept {
        const int x0 = static_cast<int>(std::floor(prx + prev_jitter_.x - 0.5f));
        const int y0 = static_cast<int>(std::floor(pry + prev_jitter_.y - 0.5f));
        for (int k = 0; k < 4; ++k) {
            const int qx = std::clamp(x0 + (k & 1), 0, prev_rw_ - 1), qy = std::clamp(y0 + (k >> 1), 0, prev_rh_ - 1);
            const float d = prev_depth_[index(qx, qy, prev_rw_)];
            if (!std::isfinite(d) || d <= 0.f || d >= limit) return false;
        }
        return true;
    }

    // True when every normal around this point last frame faced another way.
    bool turned_away(float prx, float pry, Rgb n, float limit) const noexcept {
        if (!finite(n) || (n.r == 0.f && n.g == 0.f && n.b == 0.f)) return false;
        const int x0 = static_cast<int>(std::floor(prx + prev_jitter_.x - 0.5f));
        const int y0 = static_cast<int>(std::floor(pry + prev_jitter_.y - 0.5f));
        for (int k = 0; k < 4; ++k) {
            const int qx = std::clamp(x0 + (k & 1), 0, prev_rw_ - 1), qy = std::clamp(y0 + (k >> 1), 0, prev_rh_ - 1);
            const Rgb p = prev_normal_[index(qx, qy, prev_rw_)];
            if (!finite(p) || (p.r == 0.f && p.g == 0.f && p.b == 0.f) || n.r * p.r + n.g * p.g + n.b * p.b >= limit)
                return false;
        }
        return true;
    }

    // Lanczos-3 over the 6x6 taps that hold samples, limited to the inner 2x2.
    // `luma` is the plain mean brightness of those taps.
    bool sample_history(float fx, float fy, Texel& out, float& luma) const noexcept {
        const float x0 = std::floor(fx), y0 = std::floor(fy);
        const float tx = fx - x0, ty = fy - y0;
        float wx[6], wy[6];
        for (int i = 0; i < 6; ++i) {
            wx[i] = lanczos(static_cast<float>(i - 2) - tx, 3.f);
            wy[i] = lanczos(static_cast<float>(i - 2) - ty, 3.f);
        }
        Rgb sum{}, lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
        float wsum = 0.f, bsum = 0.f, samples = 0.f, ysum = 0.f, n = 0.f;
        for (int j = 0; j < 6; ++j)
            for (int i = 0; i < 6; ++i) {
                const int qx = std::clamp(static_cast<int>(x0) + i - 2, 0, width_ - 1);
                const int qy = std::clamp(static_cast<int>(y0) + j - 2, 0, height_ - 1);
                Texel h = history_[index(qx, qy, width_)];
                if (h.w <= 0.f) continue;
                // Tap by tap: brightness and limits need the re-exposed values.
                if (hdr_ && exposure_ratio_ != 1.f) h.c = reexpose(h.c, exposure_ratio_);
                const float w = wx[i] * wy[j];
                sum = {sum.r + w * h.c.r, sum.g + w * h.c.g, sum.b + w * h.c.b};
                wsum += w;
                ysum += to_ycocg(h.c).r;
                n += 1.f;
                if (i < 2 || i > 3 || j < 2 || j > 3) continue;
                const float b = (i == 2 ? 1.f - tx : tx) * (j == 2 ? 1.f - ty : ty);
                if (b <= 0.f) continue;
                lo = {(std::min)(lo.r, h.c.r), (std::min)(lo.g, h.c.g), (std::min)(lo.b, h.c.b)};
                hi = {(std::max)(hi.r, h.c.r), (std::max)(hi.g, h.c.g), (std::max)(hi.b, h.c.b)};
                bsum += b;
                samples += b * h.w;
            }
        if (bsum <= 0.f || wsum <= 0.25f) return false;
        out.c = {std::clamp(sum.r / wsum, lo.r, hi.r), std::clamp(sum.g / wsum, lo.g, hi.g),
                 std::clamp(sum.b / wsum, lo.b, hi.b)};
        out.w = samples / bsum;
        luma = ysum / n;
        return true;
    }

    std::vector<Texel> history_{};
    std::vector<float> prev_depth_{};
    std::vector<Rgb> prev_normal_{};
    float prev_exposure_{1.f}, exposure_ratio_{1.f};
    Jitter2 prev_jitter_{};
    int prev_rw_{0}, prev_rh_{0}, width_{0}, height_{0};
    bool hdr_{false};
    bool published_{false};
};

} // namespace mtb::lsr::temporal

