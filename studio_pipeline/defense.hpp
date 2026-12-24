#pragma once
#include "martial.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace mtb::defense {
// Inputs are available to a spectator before this tick's controllers are read.
// Distances use quarter stage units. Times use 120 Hz simulation ticks.
enum Feature { Contact, Gap, BeyondReach, UntilHit, ActiveLeft, Remaining, Age, FeatureCount };
using Observation=std::array<int,FeatureCount>;
enum Action { Wait, Close, Guard, Cover, Jab, Uppercut, SideKick, ActionCount };
struct Node {int feature,threshold,left,right;Action action;};
inline Observation observe(const fighting::MatchRuntime& match,const martial::Bounds& p,bool blocked){
    const auto& move=martial::moves[martial::current(match,1)];
    const int age=int(match.move_age(1));
    const auto& left=p[p[0].x<p[1].x?0:1];
    const int gap=int(std::lround(4*std::max(0.,std::abs(p[0].x-p[1].x)-left.width)));
    return {int(blocked),gap,gap-int(4*move.reach),int(move.begin)-age,
            int(move.end)-age,int(move.duration)-age,age};
}
inline bool counter(Action a){return a==Jab||a==Uppercut||a==SideKick;}
inline input::GamepadState pad(Action a,const martial::Bounds& p){
    input::GamepadState result{};
    result.connected=true;
    if(a==Close||a==Cover)result.lx=p[0].x>p[1].x?1.:-1.;
    if(a==Guard||a==Cover)result.buttons=martial::guard;
    if(counter(a))result.buttons=martial::moves[a==Jab?1:a==Uppercut?3:5].button;
    return result;
}
template<class Tree>
Action predict(const Tree& tree,const Observation& x){
    int i=0;
    while(tree[i].feature>=0){
        const auto& n=tree[i];
        i=x[n.feature]<=n.threshold?n.left:n.right;
    }
    return tree[i].action;
}
}
