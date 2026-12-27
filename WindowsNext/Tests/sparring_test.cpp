#include "../../studio_pipeline/sparring.hpp"
#include <iostream>

using namespace mtb::sparring;
using namespace mtb::fighting;

static unsigned hp(const MatchRuntime& m,unsigned team){
    const auto value=m.roster().active_health(team);
    return value?value->hp:0;
}

int main(int argc,char** argv){
    if(argc!=2)return 1;
    MatchRuntime match;
    Positions positions{};
    Bout bout(match,positions);
    bout.start({});
    bout.advance(.08,{});
    if(!bout.paused || positions[1].x!=500 || bout.custom())return 2;
    bout.paused=false;
    Pad disconnected{};
    disconnected.lx=1;
    disconnected.buttons=strike;
    for(int i=0;i<200;++i)bout.advance(.01,disconnected);
    if(hp(match,1)!=900 || hp(match,2)!=1000 || positions[0].x!=100)return 3;
    bout.keys.attack=true;
    bout.pause();
    for(int i=0;i<100;++i)bout.advance(.01,{});
    if(bout.keys.attack||hp(match,1)!=900)return 4;
    bout.restart();
    Pad guarding{};
    guarding.connected=true;
    guarding.buttons=guard|strike;
    bout.paused=false;
    for(int i=0;i<200;++i)bout.advance(.01,guarding);
    if(hp(match,1)!=975 || hp(match,2)!=1000 || guarding.buttons!=(guard|strike))return 5;
    if(match.set_guard(0,true)||match.set_guard(3,true))return 6;
    std::cout<<"Normal hit 100, guarded hit 25, controller input unchanged\n";

    // Retain the original repeating-jab regression for the selectable baseline.
    bout.set_defense(false);
    for(bool player_wins:{false,true}){
        bout.restart();
        if(!bout.paused || positions[1].x!=500 || hp(match,1)!=1000)return 7;
        bout.paused=false;
        for(int i=0;i<1200 && !bout.finished();++i){
            bout.keys.right=player_wins && positions[1].x-positions[0].x>85;
            bout.keys.attack=player_wins && i%26==0;
            bout.advance(.01,{});
        }
        const auto expected=player_wins?RoundState::TeamOneWins:RoundState::TeamTwoWins;
        if(match.roster().round().state()!=expected)return 8;
        const unsigned remaining=hp(match,1)+hp(match,2);
        bout.advance(.08,{});
        if(hp(match,1)+hp(match,2)!=remaining || bout.moving(1))return 9;
    }
    std::cout<<"Both win paths and restart verified\n";
    // A player who waits for a committed attack can punish recovery.
    bout.set_defense(true);
    bout.paused=false;
    int due=-1;
    for(int i=0;i<2400&&!bout.finished();++i){
        bout.keys={};
        bout.keys.right=positions[1].x-positions[0].x>80;
        const auto id=mtb::martial::current(match,2);
        bout.keys.block=id&&match.move_age(2)<=mtb::martial::moves[id].begin;
        if(i==due){bout.keys.attack=true;bout.keys.block=false;}
        const auto before=hp(match,1);
        bout.advance(frame_seconds,{});
        if(before>hp(match,1))due=i+5;
    }
    if(match.roster().round().state()!=RoundState::TeamOneWins)return 14;
    bout.restart();
    std::swap(positions[0],positions[1]);
    bout.paused=false;
    bout.advance(.02,{});
    if(positions[1].x<=100)return 10;

    // Write only within this test's build directory. Force a constant guard policy.
    const std::filesystem::path folder=std::filesystem::path(argv[1])/"sparring-fixture";
    std::filesystem::create_directories(folder);
    const auto file=folder/"active-combat.mtb";
    if(std::filesystem::is_symlink(file))return 11;
    {
        std::ofstream out(file);
        out<<"MTBLAB1 combat\n";
        for(int i=0;i<291;++i)out<<(i==289?1:0)<<'\n';
    }
    bout.start(folder);
    bout.paused=false;
    for(int i=0;i<100;++i)bout.advance(.01,{});
    if(!bout.custom() || positions[1].x!=500 || !match.roster().active_health(2)->blocking)return 12;
    std::ofstream(file)<<"MTBLAB1 npc\n";
    try{bout.start(folder);return 13;}catch(const std::runtime_error&){}
    std::cout<<"Custom policy loaded and wrong task rejected\n";
    return 0;
}
