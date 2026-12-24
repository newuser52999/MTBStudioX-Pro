#include "../../studio_pipeline/sparring.hpp"
#include <iostream>

using namespace mtb;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" failed: " #x "\n";return 1;}}while(false)
int main(){
    const auto& palm=martial::moves[martial::palm];
    CHECK(palm.guard_break_damage==155&&palm.damage==60);
    sparring::Keyboard key{};
    key.technique=martial::palm;
    CHECK(key.combine({}).buttons==palm.button);
    key.block=true;
    CHECK(key.combine({}).buttons==martial::guard);
    // Both teams, both facings, including the strict edge of the attack box.
    for(unsigned actor:{0u,1u})for(bool reverse:{false,true})
        for(unsigned trial=0;trial<6;++trial){
            fighting::MatchRuntime match;
            CHECK(match.reset(fighting::TeamSize::Solo));
            martial::install(match);
            martial::Bounds p{{{120,0,40,100},{160+palm.reach-(trial==2?0.:1.),0,40,100}}};
            if(reverse)std::swap(p[0],p[1]);
            std::array<sparring::Pad,2> pad{};
            pad[0].connected=pad[1].connected=true;
            const unsigned other=1-actor;
            const auto hp=[&](){return match.roster().active_health(other+1);};
            for(unsigned t=0;t<palm.duration;++t){
                pad[actor].buttons=t?0:palm.button;
                const bool guard=trial!=0&&(trial!=3||t<palm.begin);
                pad[other].buttons=guard?martial::guard:0;
                if(trial==4)pad[other].lx=p[other].x>p[actor].x?1.:-1.;
                if(trial==5&&t==palm.begin-1)pad[other].buttons=martial::moves[1].button;
                martial::step(match,p,t+1,pad);
                CHECK(hp());
                if(t<palm.begin)CHECK(hp()->hp==1000);
                if(t==palm.begin&&trial==1)CHECK(!hp()->blocking);
                if(t==palm.begin&&trial==2)CHECK(hp()->blocking);
            }
            const auto damage=trial==2||trial==4?0u:trial==1?palm.guard_break_damage:palm.damage;
            CHECK(hp()->hp==1000-damage);
            CHECK(!match.attacking(actor+1));
        }
    std::cout<<"Palm break verified on both sides, including guard release, retreat, jab and edge misses\n";
}
