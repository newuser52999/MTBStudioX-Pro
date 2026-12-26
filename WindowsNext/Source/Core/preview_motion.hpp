#pragma once
#include <cmath>
#include <cstddef>

namespace mtb::graphics {
// Painter order supplies a synthetic layer depth for the orthographic preview.
// Depth one is nearest. The background sits one layer behind the last quad.
struct PreviewMotion {
    float x{}, y{}, reactive{1.f};
};
template<class Vertex>
PreviewMotion preview_motion(const Vertex* current, const Vertex* previous, unsigned w, unsigned h) {
    if (!current || !previous || !w || !h) return {};
    const float dx = previous[0].x - current[0].x, dy = previous[0].y - current[0].y;
    if (!std::isfinite(dx) || !std::isfinite(dy) || std::abs(dx)>2.f || std::abs(dy)>2.f) return {};
    for (unsigned i=0; i<6; ++i) {
        const auto& a=current[i]; const auto& b=previous[i];
        // A changed atlas frame, scale or rotation invalidates this sprite's history.
        if (a.u!=b.u || a.v!=b.v || !(std::abs((b.x-a.x)-dx)<=1e-5f) ||
            !(std::abs((b.y-a.y)-dy)<=1e-5f)) return {};
    }
    return {dx*float(w)*.5f,-dy*float(h)*.5f,0.f};
}
}
