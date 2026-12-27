#pragma once
#include "martial.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace mtb::pressure {
// A plan issues legal controller inputs. It cannot start a follow-up until
// MoveExecution ends, and cannot chain off a whiff or a blocked jab.
enum class Plan : unsigned { Jab, SideKick, OneTwo, Palm, Feint, Count };
constexpr unsigned plans=unsigned(Plan::Count);
constexpr unsigned contexts=20;
inline double gap(const martial::Bounds& p){
    return std::max(0.,std::abs(p[0].x-p[1].x)-p[p[0].x<p[1].x?0:1].width);
}
inline unsigned context(unsigned guardQuarters,double distance,bool rush){
    return 10*unsigned(rush)+2*std::min(4u,guardQuarters)+unsigned(distance>=martial::moves[martial::palm].reach);
}
class Sequence {
    Plan plan_=Plan::Count;
    unsigned age_=0;
    bool closePalm_=false;
    bool struck_=false,confirmed_=false;
public:
    void start(Plan plan,bool closePalm=false){*this={};plan_=plan;closePalm_=closePalm;}
    void stop(){plan_=Plan::Count;}
    bool active()const{return plan_!=Plan::Count;}
    void observe(const martial::Impact& hit){
        if(struck_&&hit.damage&&!hit.blocked)confirmed_=true;
    }
    input::GamepadState step(const fighting::MatchRuntime& match,const martial::Bounds& p){
        input::GamepadState pad{};
        pad.connected=true;
        if(!active()||match.attacking(2))return pad;
        const double distance=gap(p),toward=p[0].x>p[1].x?1.:-1.;
        if(struck_){
            if(confirmed_&&distance<martial::moves[5].reach)pad.buttons=martial::moves[5].button;
            stop();
            return pad;
        }
        ++age_;
        if(plan_==Plan::Feint&&age_<=14){
            // Show a step in, then slip back to bait a short reply.
            pad.lx=age_<=5?toward:-toward;
            return pad;
        }
        const unsigned id=plan_==Plan::Palm?martial::palm:
            plan_==Plan::SideKick||plan_==Plan::Feint?5u:1u;
        if(closePalm_&&id==martial::palm&&distance>24&&age_<=24){
            pad.lx=toward;
            return pad;
        }
        if(distance>=martial::moves[id].reach){
            if(age_<=18)pad.lx=toward;
            else stop();
            return pad;
        }
        pad.buttons=martial::moves[id].button;
        struck_=true;
        if(plan_!=Plan::OneTwo)stop();
        return pad;
    }
};
} // namespace mtb::pressure
