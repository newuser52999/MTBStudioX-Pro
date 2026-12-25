// A second evaluation with new player scripts. It is not used to fit scores.
#include "../../studio_pipeline/sparring.hpp"
#include <iostream>
#include <random>
using namespace mtb;
int main(int argc,char** argv){
    fighting::MatchRuntime m;
    sparring::Positions boxes{};
    sparring::Bout bout(m,boxes);
    const std::string mode=argc>1?argv[argc-1]:"";
    const bool alternating=mode=="--switch";
    const bool live=alternating||mode=="--learn";
    const bool custom=argc==(live?3:2);
    bout.start(custom?argv[1]:"");
    if(bout.custom()!=custom)return 1;
    players::Memory memory;
    if(live)bout.attach(&memory);
    std::cout<<"level,script,wins,losses,timeouts,blocked,counters,breaks\n";
    unsigned timeouts=0;
    bool improved=true;
    const unsigned rounds=alternating?100:200;
    // Reference wins for the previous live policy (a353add), same seeds.
    constexpr unsigned bait[]={0,0,57,77},rush[]={5,48,102,160};
    constexpr unsigned switching[]={1,45,71,85};
    for(unsigned level=0;level<4;++level)for(unsigned style=0;style<3;++style){
        unsigned won=0,lost=0,timed=0,blocks=0,counters=0,breaks=0;
        bout.set_difficulty(sparring::Difficulty(level));
        const auto events=memory.get(level).events;
        for(unsigned n=0;n<rounds;++n){
            bout.restart();bout.paused=false;
            if(n%2)std::swap(boxes[0],boxes[1]);
            std::mt19937 gen((alternating?927113:308331)+n+2000*style);
            unsigned wait=2+gen()%10;
            unsigned reaction=2+gen()%12;
            unsigned range=64+gen()%36;
            unsigned transition=160+gen()%380;
            unsigned next=transition,due=5000;
            for(unsigned t=0;t<3600&&!bout.finished();++t){
                const auto id=martial::current(m,2);
                const unsigned age=m.move_age(2);
                const bool observed=id&&age>=reaction;
                // Repeated switches between defense and random attack bursts.
                // Drop a queued attack on return to defense.
                const unsigned period=transition/2;
                const bool change=alternating?(t/period)%2==1:style==2&&t>=transition;
                if(alternating&&!change&&t>0&&t%period==0)due=5000;
                const bool slip=observed&&id==martial::palm&&!change;
                const bool back=slip&&age<=martial::moves[id].begin;
                const bool left=boxes[0].x>boxes[1].x;
                bout.keys={};
                if(back||std::abs(boxes[0].x-boxes[1].x)>range){
                    bout.keys.left=left!=back;
                    bout.keys.right=!bout.keys.left;
                }
                if(style==0&&!change){
                    // Block on reaction, walk out of the palm, punish hits and misses.
                    bout.keys.block=observed&&!slip&&age<=martial::moves[id].end;
                    if(observed&&age==martial::moves[id].end+1&&due>t+wait)due=t+wait;
                }else{
                    // Hold guard until a two-palm wind-up becomes visible.
                    bout.keys.block=!change&&!slip;
                    if(slip&&age==reaction)due=t+wait;
                    if(change&&t>=next){
                        due=t;next=t+43+gen()%31;
                    }
                }
                if(t==due){
                    bout.keys.block=false;
                    const auto move=change?1+gen()%5:style==1?3:alternating?5:1;
                    if(move==1)bout.keys.attack=true;
                    else bout.keys.technique=move;
                }
                const auto before=m.roster().active_health(1)->hp;
                bout.advance(martial::dt,{});
                const auto after=m.roster().active_health(1);
                if(!change&&after&&before>after->hp)due=t+wait;
                if(!boxes[0].valid()||!boxes[1].valid()||boxes[0].intersects(boxes[1]))return 2;
            }
            if(!bout.finished())++timed;
            else if(m.roster().round().state()==fighting::RoundState::TeamTwoWins)++won;
            else ++lost;
            blocks+=bout.blocks();counters+=bout.counters();breaks+=bout.breaks();
        }
        if(live&&memory.get(level).events<=events)return 4;
        timeouts+=timed;
        if(live&&!custom){
            if(style==1&&won<=(alternating?switching[level]:bait[level]))improved=false;
            if(!alternating&&style==2&&won<=rush[level])improved=false;
        }
        constexpr const char* steady[]={"reaction","guard bait","guard then rush"};
        constexpr const char* switched[]={"react-switch","bait-switch","kick-switch"};
        std::cout<<level+1<<','<<(alternating?switched[style]:steady[style])
            <<','<<won<<','<<lost<<','<<timed<<','<<blocks<<','<<counters<<','<<breaks<<std::endl;
    }
    if(timeouts)std::cerr<<timeouts<<" matches did not finish within 30 simulated seconds\n";
    if(!improved)std::cerr<<"Guard bait or rush wins fell to the previous policy baseline. Check the affected row above.\n";
    return timeouts?3:improved?0:5;
}
