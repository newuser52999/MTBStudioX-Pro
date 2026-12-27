#pragma once
#include "lab_replay.hpp"
#include "policy.hpp"
#include <iomanip>
#include <string>
#include <vector>

namespace mtb::live {
struct Input {
    bool left=false,right=false,up=false,down=false,action=false;
};
struct Decision {
    bool manual;
    lab::Controls value;
};
inline std::string mode_name(int mode){
    if(mode<0 || mode>3)throw std::invalid_argument("unknown playtest mode");
    return mode?lab::name(static_cast<lab::Task>(mode)):"jump";
}

// One independent playtest. No access to project state or system-wide input.
class Session {
    agent::Policy jumper_;
    lab::Model actor_;
    double debt_=0;
    std::vector<Decision> history_;
    lab::Controls manual_controls(const Input& keys)const{
        if(mode==1){
            if(keys.down)return {0,1,0};
            if(keys.action)return {0,0,1};
            return {1,0,0};
        }
        return {float(int(keys.right)-int(keys.left)),float(int(keys.up)-int(keys.down)),0};
    }
public:
    int mode;
    std::uint32_t seed;
    course::Game jump;
    lab::Episode scene;
    bool paused=true,manual=false,custom=false,slow=false,saved=false;
    int human_count=0;
    Session(int choice,std::uint32_t layout,const std::filesystem::path& home):
        mode(choice),seed(layout),jump(layout),scene(choice?static_cast<lab::Task>(choice):lab::Task::Combat,layout){
        const auto key=mode_name(mode);
        const auto file=home/(mode?"active-"+key+".mtb":"active.mtb");
        custom=!home.empty() && std::filesystem::exists(file);
        if(mode)actor_=custom?lab::Model::load(scene.task,file):lab::bundled(scene.task);
        else if(custom)jumper_=agent::Policy::load(file);
    }
    int status()const{return mode?scene.status:jump.status;}
    int progress()const{return mode?scene.progress:jump.next;}
    int goal()const{return mode?lab::goal(scene.task):course::hurdles;}
    int ticks()const{return mode?scene.decisions*lab::repeat:jump.tick;}
    void restart(bool next){
        if(next)seed=seed>=1999999?1000000:seed+1;
        jump=course::Game(seed);
        scene=lab::Episode(scene.task,seed);
        paused=true;
        saved=false;
        human_count=0;
        history_.clear();
        debt_=0;
    }
    void advance(double seconds,const Input& keys){
        if(paused || status() || !std::isfinite(seconds) || seconds<=0)return;
        // Limit catch-up after a stalled window. Physics always runs at 120 Hz.
        debt_+=std::min(seconds,.25)*course::hz*(slow?.5:1.);
        const int interval=mode?lab::repeat:1;
        while(debt_+1e-9>=interval && !status()){
            debt_-=interval;
            if(mode){
                auto value=manual?manual_controls(keys):actor_.predict(scene.observe());
                history_.push_back({manual,value});
                human_count+=manual?1:0;
                scene.step(value);
            }else{
                bool press=false;
                if(jump.body.grounded && jump.tick%6==0 && jump.next<course::hurdles){
                    press=manual?keys.action:jumper_.jump(jump.observe());
                    history_.push_back({manual,{float(press),0,0}});
                    human_count+=manual?1:0;
                }
                jump.step(press);
            }
        }
    }
    bool can_teach()const{return status()==1 && human_count>0 && !saved && seed>=1000000 && seed<=1999999;}
    bool save(const std::filesystem::path& home){
        if(home.empty() || !can_teach())return false;
        const auto folder=home/"Demonstrations"/mode_name(mode);
        std::filesystem::create_directories(folder);
        const auto stem=std::to_string(seed);
        auto dest=folder/(stem+".play");
        if(std::filesystem::exists(dest))return false;
        const auto temp=folder/(stem+".part");
        std::ofstream out(temp);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.imbue(std::locale::classic());
        out<<"MTBPLAY1 "<<mode_name(mode)<<' '<<seed<<'\n'<<std::setprecision(9);
        for(const auto& item:history_){
            out<<item.manual;
            for(float value:item.value)out<<' '<<value;
            out<<'\n';
        }
        out.close();
        std::filesystem::rename(temp,dest);
        saved=true;
        return true;
    }
};
} // namespace mtb::live
