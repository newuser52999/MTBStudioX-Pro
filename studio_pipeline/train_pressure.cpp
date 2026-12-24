// Counterfactual training for the neutral policy's attack choices. Each
// candidate gets the same opponent, movement, guard timing and reply delay.
#include "pressure.hpp"
#include "guard_response.hpp"
#include <fstream>
#include <iostream>
#include <random>
#include <string>

namespace {
using namespace mtb;
using namespace mtb::pressure;
constexpr const char* names[]={"Jab","SideKick","OneTwo","Palm","Feint"};
static_assert(std::size(names)==plans);
struct Scenario {
    unsigned reaction,reply,target;
    bool guards,reverse,challenge;
    double gap;
};
Scenario scenario(unsigned key,std::mt19937& rng){
    const unsigned quarters=key%10/2;
    const bool reverse=rng()%2!=0;
    const unsigned q4=key%2?196+rng()%44:72+rng()%124;
    // Vary reply windows independently of the guard style. Some opponents
    // never retaliate. Some rush on approach before seeing a button press.
    const unsigned reaction=1u+unsigned(rng()%8);
    const unsigned replyKind=unsigned(rng()%4);
    const unsigned reply=replyKind==0?1000u:replyKind==1?24u+unsigned(rng()%20):1u+unsigned(rng()%15);
    const unsigned target=25u+unsigned(rng()%42);
    const bool guards=rng()%4<quarters;
    const bool challenge=rng()%10<(key>=10?8u:1u);
    return {reaction,reply,target,guards,reverse,challenge,q4*.25};
}
int play(const Scenario& s,Plan plan){
    fighting::MatchRuntime match;
    if(!match.reset(fighting::TeamSize::Solo))throw std::runtime_error("reset");
    martial::install(match);
    martial::Bounds p{{{215,0,40,100},{255+s.gap,0,40,100}}};
    if(s.reverse)std::swap(p[0],p[1]);
    defense::Response response;
    Sequence decision;
    decision.start(plan);
    unsigned reply=s.challenge?s.reaction+2:1000;
    int score=0;
    for(unsigned tick=0;tick<84;++tick){
        auto id=martial::current(match,2);
        input::GamepadState player{};
        player.connected=true;
        if(gap(p)>s.target)player.lx=s.reverse?-1.:1.;
        if(s.guards&&id&&match.move_age(2)>=s.reaction&&match.move_age(2)<=martial::moves[id].end)
            player.buttons=martial::guard;
        if(tick==reply)player.buttons=martial::moves[1].button;
        const auto react=response.choose(match,p,{});
        if(react)decision.stop();
        const auto bot=react?*react:decision.step(match,p);
        const auto hits=martial::step(match,p,tick+1,{player,bot});
        response.record(match,hits);
        decision.observe(hits[1]);
        if(hits[1].damage&&reply>tick)reply=tick+s.reply;
        score+=int(hits[1].damage)-int(hits[0].damage);
    }
    return score;
}
} // namespace
int main(int argc,char** argv){
    try{
        if(argc!=3){std::cerr<<"Usage: train_pressure pressure_scores.inc pressure.csv\n";return 2;}
        constexpr int trials=256;
        std::ofstream out(argv[1]),csv(argv[2]);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        csv.exceptions(std::ios::failbit|std::ios::badbit);
        csv<<"guard_quarters,range,frequent_attacks,plan,exchanges,total_hp_advantage,mean_hp_advantage\n";
        out<<"// Total HP advantage from 256 matched exchanges per context and plan.\n";
        std::mt19937 rng(160240u);
        for(unsigned key=0;key<contexts;++key){
            std::array<int,plans> sums{};
            for(int n=0;n<trials;++n){
                const auto bot=scenario(key,rng);
                for(unsigned i=0;i<plans;++i)sums[i]+=play(bot,Plan(i));
            }
            out<<"{";
            for(unsigned i=0;i<plans;++i){
                out<<(i?",":"")<<sums[i];
                csv<<key%10/2<<','<<(key%2?"far":"near")<<','<<(key>=10)<<','<<names[i]<<','<<trials<<','<<sums[i]
                   <<','<<double(sums[i])/trials<<'\n';
            }
            out<<"},\n";
            std::cout<<"Context "<<key<<" best plan "<<names[std::max_element(sums.begin(),sums.end())-sums.begin()]<<'\n';
        }
        out.close();csv.close();
        std::cout<<trials*contexts*plans<<" exchanges completed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
