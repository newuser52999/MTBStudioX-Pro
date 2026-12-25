#pragma once
#include "defense.hpp"
#include "player_memory.hpp"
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
inline Action reply(const players::Habits& history,unsigned move,const Observation& x,Action base){
    // Choose only a reply that can arrive before the visible recovery ends.
    // Prefer reach after repeated backsteps, or a quick jab after failed kicks.
    const int left=x[Remaining],gap=x[Gap];
    const bool withdrawing=history.withdraw[move].likely(2);
    const auto& kick=history.counters[2];
    const bool failedKicks=kick.n>=3&&kick.yes*2<kick.n;
    const auto fits=[&](unsigned id){
        const auto& technique=martial::moves[id];
        return gap<int(4*technique.reach)&&left>int(technique.begin);
    };
    if(gap>=int(4*martial::moves[5].reach))return Close;
    if(left<=int(martial::moves[1].begin))return Wait;
    if(fits(5)&&
       (gap>=228||(withdrawing&&gap>=176&&!failedKicks)))return SideKick;
    if(!fits(1))return Close;
    if(withdrawing||failedKicks||left<=int(martial::moves[3].begin))return Jab;
    constexpr Action choices[]={Jab,Uppercut,SideKick};
    for(unsigned i=0;i<3;++i){
        if(history.replies[i].likely(2)&&fits(1+2*i))
            return choices[i];
    }
    if(gap<172&&left>=16)return Uppercut;
    if((base==Uppercut&&!fits(3))||(base==SideKick&&!fits(5)))return Jab;
    return base;
}
class Response {
    bool tookDamage_=false;
    unsigned attempts_=0,reaction_=1,blockAge_=0;
    bool answered_=false,pending_=false,tryCounter_=false;
    static unsigned mix(unsigned x){
        x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
    }
public:
    bool pending()const{return pending_;}
    void record(const fighting::MatchRuntime& match,const martial::Impacts& hits){
        if(hits[0].damage)tookDamage_=true;
        if(hits[0].blocked)blockAge_=match.move_age(1);
        if(hits[1].damage||!match.attacking(2))pending_=false;
    }
    std::optional<input::GamepadState> choose(const fighting::MatchRuntime& match,
            const martial::Bounds& positions,const Timing& timing,const players::Habits* history=nullptr){
        if(!match.attacking(1))return std::nullopt;
        const unsigned age=match.move_age(1);
        if(age==1){
            blockAge_=0;answered_=tookDamage_=false;
            const auto sample=mix(++attempts_);
            reaction_=timing.earliest+sample%(timing.variation+1);
            tryCounter_=(sample>>12)%10<timing.countersPerTen;
        }
        if(age<reaction_||answered_)return std::nullopt;
        const auto state=observe(match,positions,blockAge_!=0);
        const unsigned move=martial::current(match,1);
        // A clean miss of any technique can leave an opening. Use the end
        // of its active window as the start of the usual counter delay.
        const bool avoided=history&&!tookDamage_&&state[ActiveLeft]<=0;
        if(!blockAge_&&state[ActiveLeft]<=0&&!avoided)return std::nullopt;
        if(match.attacking(2))return pad(Wait,positions);
        if(move==martial::palm&&!avoided){
            if(history&&state[Gap]>=216)return pad(Wait,positions);
            // An open guard takes glancing damage. Try to leave the hitbox.
            auto step=pad(Close,positions);step.lx=-step.lx;
            return step;
        }
        Action action=avoided?Jab:predict(learned,state);
        if(counter(action)){
            const auto contact=avoided?martial::moves[move].end:blockAge_;
            if(!contact||!tryCounter_||age<contact+timing.counterDelay)return pad(Wait,positions);
            if(history)action=reply(*history,move,state,action);
            if(counter(action))answered_=pending_=true;
        }
        return pad(action,positions);
    }
};
} // namespace mtb::defense
