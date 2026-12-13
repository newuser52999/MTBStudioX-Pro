#pragma once
#include "fighting_match_runtime.hpp"
#include "stage_finishers.hpp"

namespace mtb::fighting {

// Fighting-mode composition root for match state plus stage-local finishers.
// Rendering and actual cinematic presentation are supplied by the host runtime.
class FightingStageRuntime {
    MatchRuntime match_;
    mtb::stage::StageFinishers finishers_;
    mtb::stage::StageEffects effects_;
public:
    bool reset(TeamSize size,unsigned hp=1000,bool automatic=true) {
        effects_.clear();
        return match_.reset(size,hp,automatic);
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

} // namespace mtb::fighting
