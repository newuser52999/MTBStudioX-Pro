#pragma once
#include "platformer_motion.hpp"
#include "audio_gameplay_events.hpp"
#include "scene2d.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace mtb::platformer {

// Connects the reusable movement model to renderer-neutral stage geometry.
// The selected physics provider can replace this AABB adapter at runtime.
inline bool advance_with_collision(Motion& motion,const Tuning& tuning,Input input,double dt,
                                    double width,double height,
                                    const std::vector<mtb::scene2d::Bounds>& solids,mtb::audio::GameplayAudioEvents* audio_events=nullptr) {
    if (!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||
        !std::isfinite(dt)||dt<=0||dt>0.1||
        !valid_tuning(tuning)||!valid_motion(motion)) return false;
    for (const auto& solid:solids) if (!solid.valid()) return false;

    const Motion original=motion;
    const bool was_grounded=motion.grounded;
    const double old_x=motion.x, old_y=motion.y;
    step(motion,tuning,input,dt);
    if (!valid_motion(motion)) { motion=original; return false; }
    const double dx=motion.x-old_x, dy=motion.y-old_y;
    double allowed_x=dx;
    for (const auto& solid:solids) {
        if (solid.width<=0||solid.height<=0) continue;
        if (old_y>=solid.y+solid.height||old_y+height<=solid.y) continue;
        if (dx>0 && old_x+width<=solid.x)
            allowed_x=std::min(allowed_x,solid.x-old_x-width);
        else if (dx<0 && old_x>=solid.x+solid.width)
            allowed_x=std::max(allowed_x,solid.x+solid.width-old_x);
    }
    motion.x=old_x+allowed_x;
    if (std::abs(allowed_x-dx)>1e-9) motion.vx=0;

    double allowed_y=dy;
    bool grounded=false;
    for (const auto& solid:solids) {
        if (solid.width<=0||solid.height<=0) continue;
        if (motion.x>=solid.x+solid.width||motion.x+width<=solid.x) continue;
        if (dy>0 && old_y+height<=solid.y && old_y+height+dy>=solid.y) {
            allowed_y=std::min(allowed_y,solid.y-old_y-height);
            grounded=true;
        } else if (dy<0 && old_y>=solid.y+solid.height && old_y+dy<=solid.y+solid.height) {
            allowed_y=std::max(allowed_y,solid.y+solid.height-old_y);
        }
    }
    motion.y=old_y+allowed_y;
    if (std::abs(allowed_y-dy)>1e-9) motion.vy=0;
    motion.grounded=grounded;
    if (!valid_motion(motion)) { motion=original; return false; }
    if(!was_grounded&&grounded&&audio_events)audio_events->platformer_land();
    return true;
}

} // namespace mtb::platformer
