#pragma once
#include "defense.hpp"
#include <optional>

namespace mtb::defense {
inline constexpr Node learned[]={
#include "defense_tree.inc"
};
struct Timing {
    unsigned earliest=1,variation=0,counterDelay=0,countersPerTen=10;
};

// The same guard and counter controller runs in training and in the preview.
// Tick delays are independent of render time and of the incoming move type.
class Response {
    unsigned attempts_=0,reaction_=1,blockAge_=0;
    bool answered_=false,pending_=false,tryCounter_=false;
    static unsigned mix(unsigned x){
        x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
    }
public:
    bool pending()const{return pending_;}
    void record(const fighting::MatchRuntime& match,const martial::Impacts& hits){
        if(hits[0].blocked)blockAge_=match.move_age(1);
        if(hits[1].damage||!match.attacking(2))pending_=false;
    }
    std::optional<input::GamepadState> choose(const fighting::MatchRuntime& match,
            const martial::Bounds& positions,const Timing& timing){
        if(!match.attacking(1))return std::nullopt;
        const unsigned age=match.move_age(1);
        if(age==1){
            blockAge_=0;answered_=false;
            const auto sample=mix(++attempts_);
            reaction_=timing.earliest+sample%(timing.variation+1);
            tryCounter_=(sample>>12)%10<timing.countersPerTen;
        }
        if(age<reaction_||answered_)return std::nullopt;
        const auto state=observe(match,positions,blockAge_!=0);
        if(!blockAge_&&state[ActiveLeft]<=0)return std::nullopt;
        if(match.attacking(2))return pad(Wait,positions);
        if(martial::current(match,1)==martial::palm){
            // An open guard takes glancing damage. Try to leave the hitbox.
            auto step=pad(Close,positions);step.lx=-step.lx;
            return step;
        }
        const Action action=predict(learned,state);
        if(counter(action)){
            if(!blockAge_||!tryCounter_||age<blockAge_+timing.counterDelay)return pad(Wait,positions);
            answered_=pending_=true;
        }
        return pad(action,positions);
    }
};
} // namespace mtb::defense
