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
    // Each axis is swept as a position, not a distance. A stop against a face
    // is placed so the body ends at the face or just short of it, never an ulp
    // inside: old_x+(face-old_x-width) can round past the face at fractional
    // coordinates, and the next frame then skipped that solid entirely, so the
    // player walked through walls and fell through floors. Edges within
    // contact_slack count as touching, so a body that already grazes a face
    // (an older position, another provider) still stops at it and can slide
    // along it.
    constexpr double contact_slack=1e-7;
    const auto stop_before=[](double face,double extent,double from){
        double stop=face-extent;
        for(int i=0;i<8&&stop+extent>face;++i)stop=std::nextafter(stop,-HUGE_VAL);
        return (std::max)(stop,from);
    };
    double target_x=old_x+dx;
    for (const auto& solid:solids) {
        if (solid.width<=0||solid.height<=0) continue;
        if (old_y>=solid.y+solid.height-contact_slack||old_y+height<=solid.y+contact_slack) continue;
        if (dx>0 && old_x+width<=solid.x+contact_slack)
            target_x=(std::min)(target_x,stop_before(solid.x,width,old_x));
        else if (dx<0 && old_x>=solid.x+solid.width-contact_slack)
            target_x=(std::max)(target_x,(std::min)(solid.x+solid.width,old_x));
    }
    const double allowed_x=target_x-old_x;
    motion.x=target_x;
    if (std::abs(allowed_x-dx)>1e-9) motion.vx=0;

    double target_y=old_y+dy;
    bool grounded=false;
    for (const auto& solid:solids) {
        if (solid.width<=0||solid.height<=0) continue;
        if (motion.x>=solid.x+solid.width-contact_slack||motion.x+width<=solid.x+contact_slack) continue;
        if (dy>0 && old_y+height<=solid.y+contact_slack && old_y+height+dy>=solid.y) {
            target_y=(std::min)(target_y,stop_before(solid.y,height,old_y));
            grounded=true;
        } else if (dy<0 && old_y>=solid.y+solid.height-contact_slack && old_y+dy<=solid.y+solid.height) {
            target_y=(std::max)(target_y,(std::min)(solid.y+solid.height,old_y));
        }
    }
    const double allowed_y=target_y-old_y;
    motion.y=target_y;
    if (std::abs(allowed_y-dy)>1e-9) motion.vy=0;
    motion.grounded=grounded;
    if (!valid_motion(motion)) { motion=original; return false; }
    if(!was_grounded&&grounded&&audio_events)audio_events->platformer_land();
    return true;
}

} // namespace mtb::platformer
