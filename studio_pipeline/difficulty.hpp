#pragma once
#include "guard_response.hpp"
#include "pressure.hpp"

namespace mtb::sparring {
enum class Difficulty : unsigned { Easy, Normal, Hard, ExtraHard };
struct Profile {
    const wchar_t* name;
    defense::Timing timing;
    int thinkTicks,restTicks;
    unsigned adaptivePerThree;
};
inline constexpr Profile profiles[]={
    {L"Easy",       {10, 8,9, 3},18,96,0},
    {L"Normal",     { 7,11,5, 8},12,72,1},
    {L"Hard",       { 5, 8,2, 8},10,60,2},
    {L"Extra Hard", { 1, 0,0,10}, 8,52,3}
};
inline const Profile& profile(Difficulty level){
    return profiles[unsigned(level)<std::size(profiles)?unsigned(level):unsigned(Difficulty::Normal)];
}
}
namespace mtb::pressure {
inline constexpr int scores[][plans]={
#include "pressure_scores.inc"
};
static_assert(std::size(scores)==contexts);
inline Plan best(unsigned guards,double gap,bool rush){
    const auto& row=scores[context(guards,gap,rush)];
    return Plan(std::max_element(std::begin(row),std::end(row))-std::begin(row));
}

// Only remember this round. Count blocks on our own initiated contacts:
// a forced counter during recovery says nothing about the player's guard habits.
class Reads {
    std::array<unsigned,4> guarded_{};
    unsigned used_=0,index_=0,quiet_=120;
    bool palmHit_=false,palmMissed_=false;
public:
    void watch(const fighting::MatchRuntime& match){
        if(quiet_<120)++quiet_;
        if(match.move_age(1)==1&&!match.attacking(2))quiet_=0;
    }
    void trackPalm(const fighting::MatchRuntime& match,const martial::Impact& hit){
        if(martial::current(match,2)!=martial::palm)return;
        const auto age=match.move_age(2);
        if(age==1)palmHit_=false;
        if(hit.damage)palmHit_=true;
        // Count a miss only after the last active frame, never on startup.
        if(age==martial::moves[martial::palm].end)palmMissed_=!palmHit_;
    }
    void record(const martial::Impact& hit){
        if(!hit.damage)return;
        guarded_[index_]=unsigned(hit.blocked||hit.broken);
        index_=(index_+1)%4;
        if(used_<4)++used_;
    }
    unsigned guardQuarters()const{
        unsigned count=0;
        for(auto g:guarded_)count+=g;
        return used_?(4*count+used_/2)/used_:0;
    }
    Plan decide(double distance){
        const Plan chosen=best(guardQuarters(),distance,quiet_<75);
        // A retreat can make the contact history stale. Probe with longer
        // reach once before committing to another short-range break.
        const bool chase=palmMissed_&&chosen==Plan::Palm;
        palmMissed_=false;
        return chase?Plan::SideKick:chosen;
    }
};
}
