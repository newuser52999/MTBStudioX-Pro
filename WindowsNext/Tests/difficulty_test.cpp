#include "../../studio_pipeline/sparring.hpp"
#include <iostream>
#include <random>

namespace {
using namespace mtb;
using sparring::Difficulty;
constexpr const char* names[]={"Easy","Normal","Hard","ExtraHard","Original"};
struct Stats {
    unsigned wins=0,losses=0,timeouts=0,blocks=0,contacts=0,counters=0,breaks=0;
    void add(const sparring::Bout& bout){
        if(!bout.finished())++timeouts;
        else if(bout.match().roster().round().state()==fighting::RoundState::TeamTwoWins)++wins;
        else ++losses;
        blocks+=bout.blocks();counters+=bout.counters();breaks+=bout.breaks();
    }
    void print(unsigned index,const char* name)const{
        std::cout<<names[index]<<" "<<name<<" wins "<<wins<<" losses "<<losses<<" timeouts "<<timeouts
            <<" blocks "<<blocks<<"/"<<contacts<<" counters "<<counters<<" breaks "<<breaks<<std::endl;
    }
};

// Reproduce the original 100 patient jab-punish cases without using trainer seeds.
Stats reactive(sparring::Bout& bout){
    Stats stats;
    const auto& m=bout.match();
    const auto& p=bout.positions();
    for(unsigned reaction:{3,6,9,12,15})for(int wait:{2,5,8,11})for(int gap:{70,80,90,100,110}){
        bout.restart();bout.paused=false;
        int due=-1;
        for(int t=0;t<2400&&!bout.finished();++t){
            bout.keys={};
            bout.keys.right=p[1].x-p[0].x>gap;
            const auto id=martial::current(m,2);
            bout.keys.block=id&&m.move_age(2)>=reaction&&m.move_age(2)<=martial::moves[id].end;
            if(t==due){bout.keys.attack=true;bout.keys.block=false;}
            const auto hp=m.roster().active_health(1)->hp;
            const auto hpBefore=m.roster().active_health(2)->hp;
            bout.advance(martial::dt,{});
            const auto* hpAfter=m.roster().active_health(2);
            if(!hpAfter||hpAfter->hp<hpBefore)++stats.contacts;
            const auto player=m.roster().active_health(1);
            if(player&&player->hp<hp)due=t+wait;
        }
        stats.add(bout);
    }
    return stats;
}

// Three independent player styles. All variants use identical seeds at each
// level. Left and right starts alternate. No knowledge of the bot's plans.
Stats mixed(sparring::Bout& bout,sparring::Positions& p,unsigned style){
    Stats stats;
    const auto& m=bout.match();
    for(unsigned round=0;round<100;++round){
        bout.restart();bout.paused=false;
        if(round%2)std::swap(p[0],p[1]);
        std::mt19937 rng(121003+round+style*4099);
        unsigned next=15+rng()%95;
        unsigned target=62+rng()%50;
        unsigned guardUntil=0;
        for(unsigned tick=0;tick<2400&&!bout.finished();++tick){
            bout.keys={};
            const bool left=p[0].x>p[1].x;
            const auto id=martial::current(m,2);
            const unsigned age=m.move_age(2);
            const bool retreat=style==2&&id==martial::palm&&age>5;
            if(retreat||std::abs(p[0].x-p[1].x)>target){
                bout.keys.left=left!=retreat;
                bout.keys.right=!bout.keys.left;
            }
            if(style==1)bout.keys.block=tick<guardUntil;
            if(style==2&&id&&age>4&&age<=martial::moves[id].end)bout.keys.block=!retreat;
            if(tick==next){
                const unsigned move=style==0?1+rng()%5:1+rng()%6;
                if(!retreat){
                    bout.keys.block=false;
                    if(move==1)bout.keys.attack=true;
                    else bout.keys.technique=move;
                }
                target=62+rng()%50;
                next+=martial::moves[move].duration+(style==0?1+rng()%10:10+rng()%52);
                if(style==1&&rng()%2)guardUntil=next-1;
            }
            const auto hpBefore=m.roster().active_health(2)->hp;
            bout.advance(martial::dt,{});
            const auto* hpAfter=m.roster().active_health(2);
            if(!hpAfter||hpAfter->hp<hpBefore)++stats.contacts;
        }
        stats.add(bout);
    }
    return stats;
}
}

int main(int argc,char** argv){
    fighting::MatchRuntime match;
    sparring::Positions p{};
    sparring::Bout bout(match,p);
    bout.start(argc==2?argv[1]:"");
    if(bout.custom()!=(argc==2)||bout.difficulty()!=Difficulty::Normal)return 1;
    const auto original=[&](){bout.set_defense(false);return reactive(bout);}();
    original.print(4,"patient");
    unsigned previousWins=0,previousBlocks=0,previousContacts=0,previousPatient=0;
    bool ordered=true;
    for(unsigned i=0;i<4;++i){
        bout.set_difficulty(Difficulty(i));
        if(!bout.paused||!bout.defense_enabled()||bout.blocks()||bout.counters()||bout.breaks())return 2;
        const Stats patient=reactive(bout),rush=mixed(bout,p,0),varied=mixed(bout,p,1),evasive=mixed(bout,p,2);
        patient.print(i,"patient");rush.print(i,"rush");varied.print(i,"mixed");evasive.print(i,"evasive");
        const unsigned wins=patient.wins+rush.wins+varied.wins+evasive.wins;
        const unsigned blocks=rush.blocks+varied.blocks+evasive.blocks;
        const unsigned contacts=rush.contacts+varied.contacts+evasive.contacts;
        std::cout<<names[i]<<" total wins "<<wins<<"/400"<<std::endl;
        // A faster win can end the round before as many attacks reach P2.
        if(!contacts||(i&&(wins<=previousWins||blocks*previousContacts<=previousBlocks*contacts||
                           patient.wins<previousPatient)))ordered=false;
        previousContacts=contacts;
        previousWins=wins;previousBlocks=blocks;previousPatient=patient.wins;
        if(bout.difficulty()!=Difficulty(i))return 3;
    }
    if(!ordered||previousPatient<=original.wins){
        std::cerr<<"Expected increasing total wins and block rates, and no decrease against the patient script\n";
        return 4;
    }
}
