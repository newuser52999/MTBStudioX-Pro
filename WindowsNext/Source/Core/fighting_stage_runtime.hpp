#pragma once
#include "fighting_match_runtime.hpp"
#include "stage_finishers.hpp"
#include "sprite_render_commands.hpp"
#include <vector>

namespace mtb::fighting {

// Fighting-mode composition root for match state plus stage-local finishers.
// Rendering and actual cinematic presentation are supplied by the host runtime.
class FightingStageRuntime {
    MatchRuntime match_;
    mtb::stage::StageFinishers finishers_;
    mtb::stage::StageEffects effects_;
public:
    bool reset(TeamSize size,unsigned hp=1000,bool automatic=true) {
        // Preserve the current stage if the requested match configuration is
        // invalid. Clear stage-local state only after the match reset succeeds.
        if (!match_.reset(size,hp,automatic)) return false;
        finishers_.clear();
        effects_.clear();
        return true;
    }
    MatchRuntime& match() { return match_; }
    mtb::stage::StageFinishers& finishers() { return finishers_; }
    const mtb::stage::StageEffects& effects() const { return effects_; }
    bool add_finisher(mtb::stage::FinisherKind kind,double x,double y,
                      double duration,double cooldown=0) {
        return finishers_.add(kind,x,y,duration,cooldown);
    }
    bool actor_entered(const mtb::scene2d::Bounds& actor) {
        return finishers_.activate_overlapping(actor,effects_);
    }
    bool advance_stage(double seconds) {
        if (!finishers_.advance(seconds)) return false;
        return effects_.advance(seconds);
    }
    // One fixed simulation step: age finishers and effects, then trigger on overlap.
    bool step(double seconds,const mtb::scene2d::Bounds& first,const mtb::scene2d::Bounds& second) {
        if (!advance_stage(seconds)) return false;
        actor_entered(first);
        actor_entered(second);
        return true;
    }
};

// Maps effect particles from the 640-wide arena to preview pixels. top and unit_y
// place arena y=0 and set the pixel height of one arena unit.
inline std::vector<mtb::sprites::RenderSprite> effect_sprites(const mtb::stage::StageEffects& effects,
        std::uint64_t texture,double scale_x,double top,double unit_y,double size) {
    std::vector<mtb::sprites::RenderSprite> out;
    out.reserve(effects.size());
    for (const auto& e : effects.all()) {
        mtb::sprites::RenderSprite sprite{};
        sprite.sprite.bounds={e.x*scale_x-size*.5,top+e.y*unit_y-size*.5,size,size};
        sprite.texture_id=texture;
        sprite.u1=1; sprite.v1=1;
        out.push_back(sprite);
    }
    return out;
}

} // namespace mtb::fighting
