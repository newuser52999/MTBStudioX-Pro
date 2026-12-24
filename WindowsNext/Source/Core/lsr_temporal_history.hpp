#pragma once
// MTB LSR temporal history: CPU reference for reprojected accumulation.
//
// Immutable history: the published frame is read-only and is never written
// while it is the history. resolve() reads it and writes a separate back
// buffer, then swaps, so no pixel can read a value written in the same
// resolve. Inputs that alias either buffer are refused. (The buffer published
// one frame earlier is reused as the next back buffer.)
//
// Per pixel: reproject with the motion vector (current -> previous, pixels),
// sample the previous colour bilinearly over only the taps whose depth and
// normal match this surface, clamp that history to the current 3x3 colour
// box, and blend with alpha = max(1/(n+1), min_alpha). A rejected pixel
// (off screen, disoccluded by depth, normal mismatch, invalid input) restarts
// from the current sample. A camera cut, a size change or the first frame
// restarts everything. Non-finite input never enters the history.
//
// This is a verified baseline for the GPU temporal pass and for repairing
// drafts against; it is not wired into a renderer and makes no GPU claim.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mtb::lsr::temporal {

struct Rgb { float r{0}, g{0}, b{0}; };
struct Normal3 { float x{0}, y{0}, z{1}; };
struct Motion2 { float dx{0}, dy{0}; }; // previous position = current pixel centre + (dx, dy)

struct FrameInputs {
    int width{0};
    int height{0};
    const Rgb* color{nullptr};
    const float* depth{nullptr};        // linear view depth, > 0
    const Normal3* normal{nullptr};     // unit length
    const Motion2* motion{nullptr};
    // Optional: this surface's depth as the previous view saw it, from the
    // renderer's reprojection. Null means compare against `depth`.
    const float* reprojected_depth{nullptr};
    bool camera_cut{false};
};

struct Settings {
    float min_alpha{0.1f};           // (0, 1]
    std::uint16_t max_history{16};   // >= 1
    float depth_tolerance{0.05f};    // relative, >= 0
    float normal_min_cos{0.9f};      // [-1, 1]
    bool neighborhood_clamp{true};
};

enum class ResolveStatus : std::uint8_t { Ok, InvalidInputs, InvalidSettings, AliasedInputs };

struct ResolveStats {
    std::size_t accepted{0};
    std::size_t rejected_offscreen{0};
    std::size_t rejected_depth{0};
    std::size_t rejected_normal{0};
    std::size_t invalid_input{0};
    bool full_reset{false};
};

struct HistoryFrame {
    int width{0};
    int height{0};
    std::vector<Rgb> color;
    std::vector<float> depth;
    std::vector<Normal3> normal;
    std::vector<std::uint16_t> length; // samples accumulated, 0 = no valid history
};

inline bool finite(const Rgb& c) noexcept { return std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b); }
inline bool valid_settings(const Settings& s) noexcept {
    return std::isfinite(s.min_alpha) && s.min_alpha > 0.f && s.min_alpha <= 1.f && s.max_history >= 1 &&
           std::isfinite(s.depth_tolerance) && s.depth_tolerance >= 0.f && std::isfinite(s.normal_min_cos) &&
           s.normal_min_cos >= -1.f && s.normal_min_cos <= 1.f;
}

class TemporalHistory {
public:
    [[nodiscard]] ResolveStatus resolve(const FrameInputs& in, const Settings& s, ResolveStats* stats = nullptr) {
        ResolveStats st{};
        if (!valid_settings(s)) return ResolveStatus::InvalidSettings;
        if (in.width <= 0 || in.height <= 0 || !in.color || !in.depth || !in.normal || !in.motion ||
            static_cast<std::uint64_t>(in.width) * static_cast<std::uint64_t>(in.height) >
                (std::numeric_limits<std::uint32_t>::max)())
            return ResolveStatus::InvalidInputs;
        const std::size_t n = static_cast<std::size_t>(in.width) * static_cast<std::size_t>(in.height);
        if (aliases(in, front_, n) || aliases(in, back_, n)) return ResolveStatus::AliasedInputs;

        HistoryFrame& out = back_;
        out.width = in.width;
        out.height = in.height;
        out.color.assign(n, Rgb{});
        out.depth.assign(n, 0.f);
        out.normal.assign(n, Normal3{});
        out.length.assign(n, 0);

        const HistoryFrame& prev = front_;
        const bool reset = !published_ || in.camera_cut || prev.width != in.width || prev.height != in.height;
        st.full_reset = reset;

        for (int y = 0; y < in.height; ++y) {
            for (int x = 0; x < in.width; ++x) {
                const std::size_t i = idx(x, y, in.width);
                const Rgb cur = in.color[i];
                const float d = in.depth[i];
                const Normal3 nn = in.normal[i];
                const bool cur_ok = finite(cur) && std::isfinite(d) && d > 0.f && std::isfinite(nn.x) &&
                                    std::isfinite(nn.y) && std::isfinite(nn.z);
                if (!cur_ok) {
                    // Nothing from this sample enters the history.
                    ++st.invalid_input;
                    out.color[i] = Rgb{};
                    out.depth[i] = std::isfinite(d) && d > 0.f ? d : 0.f;
                    out.normal[i] = Normal3{};
                    out.length[i] = 0;
                    continue;
                }
                out.depth[i] = d;
                out.normal[i] = nn;
                if (reset) { restart(out, i, cur); continue; }

                const Motion2 m = in.motion[i];
                const float px = static_cast<float>(x) + 0.5f + m.dx;
                const float py = static_cast<float>(y) + 0.5f + m.dy;
                if (!std::isfinite(px) || !std::isfinite(py) || px < 0.f || py < 0.f ||
                    px >= static_cast<float>(in.width) || py >= static_cast<float>(in.height)) {
                    ++st.rejected_offscreen; restart(out, i, cur); continue;
                }
                float expect = d;
                if (in.reprojected_depth) {
                    expect = in.reprojected_depth[i];
                    if (!std::isfinite(expect) || expect <= 0.f) { ++st.invalid_input; restart(out, i, cur); continue; }
                }

                // Bilinear over matching taps only.
                const float fx = px - 0.5f, fy = py - 0.5f;
                const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
                const float tx = fx - static_cast<float>(x0), ty = fy - static_cast<float>(y0);
                double wsum = 0, r = 0, g = 0, b = 0;
                std::uint16_t len = (std::numeric_limits<std::uint16_t>::max)();
                bool any_depth = false, any_geom_tap = false;
                for (int k = 0; k < 4; ++k) {
                    const int sx = x0 + (k & 1), sy = y0 + (k >> 1);
                    const float w = ((k & 1) ? tx : 1.f - tx) * ((k >> 1) ? ty : 1.f - ty);
                    if (w <= 0.f || sx < 0 || sy < 0 || sx >= in.width || sy >= in.height) continue;
                    const std::size_t j = idx(sx, sy, in.width);
                    if (prev.length[j] == 0) continue;
                    any_geom_tap = true;
                    if (std::fabs(prev.depth[j] - expect) > s.depth_tolerance * expect) continue;
                    any_depth = true;
                    const Normal3 pn = prev.normal[j];
                    if (pn.x * nn.x + pn.y * nn.y + pn.z * nn.z < s.normal_min_cos) continue;
                    wsum += w; r += w * prev.color[j].r; g += w * prev.color[j].g; b += w * prev.color[j].b;
                    len = (std::min)(len, prev.length[j]);
                }
                if (wsum <= 0.0) {
                    // No tap with history, or none at this depth: disoccluded.
                    if (!any_geom_tap || !any_depth) ++st.rejected_depth; else ++st.rejected_normal;
                    restart(out, i, cur); continue;
                }
                Rgb hist{static_cast<float>(r / wsum), static_cast<float>(g / wsum), static_cast<float>(b / wsum)};
                if (s.neighborhood_clamp) hist = clamp_to_box(in, x, y, hist);
                const float alpha = (std::max)(1.f / (static_cast<float>(len) + 1.f), s.min_alpha);
                out.color[i] = Rgb{hist.r + (cur.r - hist.r) * alpha, hist.g + (cur.g - hist.g) * alpha,
                                   hist.b + (cur.b - hist.b) * alpha};
                out.length[i] = static_cast<std::uint16_t>((std::min)(static_cast<int>(len) + 1, static_cast<int>(s.max_history)));
                ++st.accepted;
            }
        }
        std::swap(front_, back_);
        published_ = true;
        if (stats) *stats = st;
        return ResolveStatus::Ok;
    }

    // The published (read-only) resolved frame.
    [[nodiscard]] const HistoryFrame& history() const noexcept { return front_; }
    [[nodiscard]] bool has_history() const noexcept { return published_; }
    void invalidate() noexcept { published_ = false; }

private:
    static std::size_t idx(int x, int y, int w) noexcept {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
    }
    static void restart(HistoryFrame& out, std::size_t i, const Rgb& cur) noexcept {
        out.color[i] = cur;
        out.length[i] = 1;
    }
    template <class T>
    static bool overlaps(const void* p, std::size_t bytes, const std::vector<T>& v) noexcept {
        if (!p || v.empty() || !bytes) return false;
        const auto a = reinterpret_cast<std::uintptr_t>(p), b = a + bytes;
        const auto c = reinterpret_cast<std::uintptr_t>(v.data()), d = c + v.size() * sizeof(T);
        return a < d && c < b;
    }
    static bool aliases(const FrameInputs& in, const HistoryFrame& f, std::size_t n) noexcept {
        const void* ptrs[] = {in.color, in.depth, in.normal, in.motion, in.reprojected_depth};
        const std::size_t sizes[] = {n * sizeof(Rgb), n * sizeof(float), n * sizeof(Normal3), n * sizeof(Motion2),
                                     n * sizeof(float)};
        for (int k = 0; k < 5; ++k)
            if (overlaps(ptrs[k], sizes[k], f.color) || overlaps(ptrs[k], sizes[k], f.depth) ||
                overlaps(ptrs[k], sizes[k], f.normal) || overlaps(ptrs[k], sizes[k], f.length))
                return true;
        return false;
    }
    static Rgb clamp_to_box(const FrameInputs& in, int x, int y, Rgb h) noexcept {
        Rgb lo{std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(),
               std::numeric_limits<float>::infinity()};
        Rgb hi{-lo.r, -lo.g, -lo.b};
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int sx = x + dx, sy = y + dy;
                if (sx < 0 || sy < 0 || sx >= in.width || sy >= in.height) continue;
                const Rgb c = in.color[idx(sx, sy, in.width)];
                if (!finite(c)) continue;
                lo = Rgb{(std::min)(lo.r, c.r), (std::min)(lo.g, c.g), (std::min)(lo.b, c.b)};
                hi = Rgb{(std::max)(hi.r, c.r), (std::max)(hi.g, c.g), (std::max)(hi.b, c.b)};
            }
        return Rgb{std::clamp(h.r, lo.r, hi.r), std::clamp(h.g, lo.g, hi.g), std::clamp(h.b, lo.b, hi.b)};
    }

    HistoryFrame front_{};
    HistoryFrame back_{};
    bool published_{false};
};

} // namespace mtb::lsr::temporal
