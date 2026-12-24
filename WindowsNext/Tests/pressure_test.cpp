#include "../../studio_pipeline/sparring.hpp"
#include <iostream>
#include <tuple>

namespace {
using namespace mtb;
using pressure::Plan;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" failed: " #x "\n";return 1;}}while(false)
auto simulate(sparring::Bout& bout,int hz){
    bout.restart();bout.paused=false;
    const auto& m=bout.match();
    // Input changes only at the common 30 Hz boundaries.
    for(int i=0;i<hz*4;++i){
        const int t=i/(hz/30);
        bout.keys={};
        bout.keys.right=t<58;
        if(t%20==7)bout.keys.technique=4;
        else if(t%20==0)bout.keys.attack=true;
        bout.advance(1./hz,{});
    }
    const auto health=[&](unsigned team){
        const auto h=m.roster().active_health(team);
        return h?h->hp:0u;
    };
    return std::make_tuple(bout.frames(),bout.positions()[0].x,bout.positions()[1].x,
        health(1),health(2),m.move_id(1),m.move_id(2),bout.blocks(),bout.counters(),bout.breaks());
}
}
int main(){
    using namespace mtb;
    pressure::Reads reads;
    CHECK(reads.decide(30)==Plan::OneTwo);
    reads.record({25,true,false});
    CHECK(reads.guardQuarters()==4&&reads.decide(30)==Plan::Palm);
    reads.record({155,false,true});
    CHECK(reads.guardQuarters()==4);
    for(int i=0;i<4;++i)reads.record({100,false,false});
    CHECK(!reads.guardQuarters()&&reads.decide(30)==Plan::OneTwo);
    CHECK(pressure::best(4,30,true)==Plan::Feint);

    for(unsigned mode=0;mode<4;++mode){
        fighting::MatchRuntime m;
        CHECK(m.reset(fighting::TeamSize::Solo));martial::install(m);
        sparring::Positions p{{{100,0,40,100},{mode==2?240.:mode==3?199.:175.,0,40,100}}};
        pressure::Sequence plan;
        plan.start(Plan::OneTwo);
        unsigned attacks=0,total=0;
        for(unsigned t=0;t<72;++t){
            sparring::Pad target{};
            target.connected=true;
            if(mode==1)target.buttons=martial::guard;
            if(mode==3)target.lx=-1.;
            const auto choice=plan.step(m,p);
            if(choice.buttons){
                CHECK(!m.attacking(2));
                if(++attacks==2)CHECK(t==martial::moves[1].duration&&choice.buttons==martial::moves[5].button);
            }
            const auto hits=martial::step(m,p,t+1,{target,choice});
            plan.observe(hits[1]);total+=hits[1].damage;
        }
        CHECK(attacks==(mode==0?2u:mode==2?0u:1u));
        CHECK(total==(mode==0?220u:mode==1?25u:0u));
        CHECK(!plan.active());
    }
    for(bool escape:{true,false}){
        fighting::MatchRuntime m;
        CHECK(m.reset(fighting::TeamSize::Solo));martial::install(m);
        sparring::Positions p{{{100,0,40,100},{180,0,40,100}}};
        pressure::Reads history;
        history.record({25,true,false});
        for(unsigned t=0;t<martial::moves[martial::palm].duration;++t){
            sparring::Pad target{},attacker{};
            target.connected=attacker.connected=true;
            target.buttons=martial::guard;
            if(escape)target.lx=-1.;
            if(t==0)attacker.buttons=martial::moves[martial::palm].button;
            const auto hits=martial::step(m,p,t+1,{target,attacker});
            history.trackPalm(m,hits[1]);
        }
        CHECK(history.decide(42)==(escape?Plan::SideKick:Plan::Palm));
        CHECK(history.decide(42)==Plan::Palm);
    }
    // An enemy may turn a step-in into a retreat. Both sides can see the tell.
    fighting::MatchRuntime match;
    sparring::Positions pos{};
    sparring::Bout bout(match,pos);bout.start({});
    for(bool mirrored:{false,true}){
        bout.restart();
        pos[1].x=182;
        if(mirrored)std::swap(pos[0],pos[1]);
        pressure::Sequence feint;feint.start(Plan::Feint);
        for(unsigned i=0;i<15;++i){
            const auto pad=feint.step(match,pos);
            const double before=pressure::gap(pos);
            if(i<14)CHECK(!pad.buttons);
            else CHECK(pad.buttons==martial::moves[5].button);
            martial::step(match,pos,i+1,{{{},pad}});
            if(i<14)CHECK(pressure::gap(pos)==before+(i<5?-1.5:1.5));
        }
    }
    for(unsigned i=0;i<4;++i){
        bout.set_difficulty(sparring::Difficulty(i));
        const auto result=simulate(bout,120);
        for(int rate:{30,60,120,240})CHECK(result==simulate(bout,rate));
        CHECK(unsigned(bout.difficulty())==i);
    }
    bout.set_difficulty(sparring::Difficulty(99));
    CHECK(bout.difficulty()==sparring::Difficulty::ExtraHard);
    std::cout<<"Guard memory, hit confirms, mirrored feints and deterministic 30-240 Hz presentation verified\n";
}
