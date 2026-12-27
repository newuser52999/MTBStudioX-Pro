#include "../../studio_pipeline/sparring.hpp"
#include <iostream>
#include <random>

namespace {
using namespace mtb;
struct Result {
    unsigned wins=0,losses=0,draws=0,blocked=0,contacts=0,counters=0;
};
Result evaluate(sparring::Bout& bout,sparring::Positions& positions,unsigned fixed){
    Result r;
    const auto& roster=bout.match().roster();
    for(unsigned trial=0;trial<(fixed?100u:200u);++trial){
        std::mt19937 rng(4147+trial); // same schedule even when the previous round ends early
        bout.restart();
        if(bout.blocks()||bout.counters()||!bout.paused)throw std::runtime_error("stale bout");
        bout.paused=false;
        const bool reverse=!fixed&&trial%2;
        if(reverse)std::swap(positions[0],positions[1]);
        unsigned next=fixed?trial%20:rng()%41;
        unsigned spacing=fixed?70+10*(trial/20):62+rng()%56;
        unsigned guardUntil=0;
        for(unsigned tick=0;tick<2400&&!bout.finished();++tick){
            bout.keys={};
            if(std::abs(positions[1].x-positions[0].x)>spacing){
                if(reverse)bout.keys.left=true;
                else bout.keys.right=true;
            }
            bout.keys.block=tick<guardUntil;
            if(tick==next){
                const unsigned move=fixed?fixed:1+rng()%5;
                if(move==1)bout.keys.attack=true;
                else bout.keys.technique=move;
                next+=martial::moves[move].duration+(fixed?6:1+rng()%28);
                if(!fixed){
                    spacing=62+rng()%56;
                    if(rng()%2)guardUntil=next-1;
                }
            }
            const unsigned hp=roster.active_health(2)->hp;
            const unsigned incoming=martial::current(bout.match(),1);
            bout.advance(martial::dt,{});
            const auto* h=roster.active_health(2);
            // KO damage clips at zero, so only classify nonlethal contacts.
            if(h&&h->hp&&h->hp<hp){
                ++r.contacts;
                const auto damage=martial::moves[incoming].damage;
                if(hp-h->hp==damage/4)++r.blocked;
                else if(hp-h->hp!=damage)throw std::runtime_error("unexpected damage");
            }
        }
        r.counters+=bout.counters();
        if(!bout.finished())++r.draws;
        else if(roster.round().state()==fighting::RoundState::TeamTwoWins)++r.wins;
        else ++r.losses;
    }
    std::cout<<(bout.defense_enabled()?"trained":"baseline")<<" move "<<fixed
        <<" wins "<<r.wins<<" losses "<<r.losses<<" timeouts "<<r.draws
        <<" blocks "<<r.blocked<<"/"<<r.contacts<<" counters "<<r.counters<<std::endl;
    return r;
}
}
int main(int argc,char** argv){
    fighting::MatchRuntime match;
    sparring::Positions positions{};
    sparring::Bout bout(match,positions);
    bout.start(argc>1?argv[1]:"");
    if(bout.custom()!=(argc>1)||!bout.defense_enabled())return 1;
    // Compare the original policy with the fastest trained response.
    bout.set_difficulty(sparring::Difficulty::ExtraHard);
    for(unsigned move=0;move<=5;++move){
        bout.set_defense(false);
        const auto before=evaluate(bout,positions,move);
        bout.set_defense(true);
        const auto after=evaluate(bout,positions,move);
        if(!before.contacts||!after.contacts||before.counters||after.counters<100||
           after.wins<=before.wins||after.blocked*before.contacts<=before.blocked*after.contacts)return 2;
        if(move&&after.blocked*100<85*after.contacts)return 3;
    }
    // An out-of-range kick must never count as a block or confirmed punish.
    bout.restart();bout.paused=false;
    bout.keys.technique=4;
    for(unsigned tick=0;tick<90;++tick){
        bout.advance(martial::dt,{});
        bout.keys={};
    }
    return bout.blocks()||bout.counters()?4:0;
}
