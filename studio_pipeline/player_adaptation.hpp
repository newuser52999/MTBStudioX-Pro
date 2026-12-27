#pragma once
#include "player_memory.hpp"
#include "difficulty.hpp"

namespace mtb::players {
// P1 actions are observed after the committed simulation step. Holding a
// guard is meaningful. An idle match, a paused match or a menu input is not.
class Exchange {
    unsigned held_=0,recent_=0,move_=0,counter_=0;
    // Keep short-term reads separate from the persisted player averages.
    // At 120 Hz, a reply is relevant for two seconds and rushes link
    // attacks whose active intervals end within 0.8 seconds of each other.
    bool responding_=false;
    unsigned retaliation_=0,pressure_=0,streak_=0;
    unsigned replyWindow_=0,replyMove_=0;
    double start_=0;
    bool timing_=false,palmHit_=false;
public:
    bool threatened(unsigned tier)const{
        constexpr unsigned needed[]={3,2,1,1};
        return retaliation_||streak_>=needed[tier];
    }
    bool pressing()const{return pressure_&&streak_>=2;}
    bool heldTwice()const{return held_>=2;}
    void record(Memory& memory,unsigned level,const fighting::MatchRuntime& m,
                const martial::Bounds& before,const martial::Bounds& after,
                const martial::Impacts& hits,bool counterPending){
        if(!memory.enabled())return;
        if(retaliation_)--retaliation_;
        if(pressure_){
            --pressure_;
            if(!pressure_)streak_=0;
        }
        if(m.move_age(1)==1){
            responding_=replyWindow_||martial::current(m,2)==martial::palm;
            held_=0;
        }
        // Classify at startup but act on it only after the active frames.
        if(m.attacking(1)&&m.move_age(1)==martial::moves[martial::current(m,1)].end){
            if(responding_)retaliation_=240;
            else {
                pressure_=96;
                if(streak_<3)++streak_;
            }
        }
        const auto* player=m.roster().active_health(1);
        if(m.move_age(1)==1||(player&&player->blocking)||before[0].x!=after[0].x)recent_=120;
        else if(recent_)--recent_;
        const unsigned strike=martial::current(m,2),age=m.move_age(2);
        if(strike==martial::palm&&age==1)palmHit_=false;
        if(!recent_)return;
        // Only a new strike after a real block can be a demonstration.
        // A held button, a whiff, chip damage or a trade is not a success.
        if(hits[1].damage){
            replyWindow_=hits[1].blocked?24u:0u;
            replyMove_=0;
        }else if(replyWindow_){
            if(m.move_age(1)==1){
                replyMove_=martial::current(m,1);
                replyWindow_=0;
            }else --replyWindow_;
        }
        if(replyMove_&&!m.attacking(1))replyMove_=0;
        if(replyMove_&&hits[0].damage){
            if(!hits[0].blocked&&(replyMove_==1||replyMove_==3||replyMove_==5)){
                memory.learn(level,[&](Habits& h){
                    for(unsigned i=0;i<3;++i)h.replies[i].add(replyMove_==1+2*i);
                });
            }
            replyMove_=0;
        }
        if(strike==martial::palm){
            if(hits[1].damage)palmHit_=true;
            if(age==martial::moves[strike].end&&!palmHit_)
                memory.learn(level,[](Habits& h){h.palmMiss.add(true);});
        }
        if(counterPending&&age==1){
            move_=martial::current(m,1);
            start_=after[0].x;
            counter_=strike==1?0u:strike==3?1u:2u;
            timing_=true;
        }
        const auto& hit=hits[1];
        if(timing_&&counterPending&&(hit.damage||age==martial::moves[strike].end)){
            memory.learn(level,[&](Habits& h){
                h.counters[counter_].add(hit.damage&&!hit.blocked);
                const double away=after[0].x<after[1].x?-1.:1.;
                h.withdraw[move_].add((after[0].x-start_)*away>1.);
            });
            timing_=false;
        }
        if(!counterPending)timing_=false;
        if(!counterPending&&hit.damage){
            held_=hit.blocked?held_+1:0;
            if(heldTwice())retaliation_=pressure_=streak_=0;
            memory.learn(level,[&](Habits& h){
                h.guard.add(hit.blocked||hit.broken);
                if(strike==martial::palm){
                    h.palmMiss.add(false);
                    h.palmRelease.add(!hit.broken);
                }
            });
        }
    }
};
// Keep Easy forgiving. A read changes technique, never speed, damage or
// eligibility. A missed palm earns a closer approach on a subsequent try.
inline bool exploit(unsigned tier,unsigned turn){
    switch(tier){
        case 0:return turn%4==2;
        case 1:return turn%2==0;
        case 2:return turn%4!=0;
        default:return true;
    }
}
inline pressure::Plan adjust(const Habits& habits,pressure::Plan plan,bool opportunity,bool heldTwice){
    using pressure::Plan;
    if(plan==Plan::SideKick)return plan; // preserve the change of attack after a miss
    // A player who changes tactics must be able to disprove old evidence.
    // Retry the palm after two fresh guards, even after repeated releases.
    const bool bait=habits.palmRelease.likely(2)&&!heldTwice;
    if(bait&&plan==Plan::Palm)return Plan::OneTwo;
    if(opportunity&&habits.guard.likely(2)&&!bait)
        return Plan::Palm;
    return plan;
}
} // namespace mtb::players
