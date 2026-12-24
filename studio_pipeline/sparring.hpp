#pragma once
#include "lab_replay.hpp"
#include "defense.hpp"
#include "../WindowsNext/Source/Core/fighting_match_runtime.hpp"
#include "../WindowsNext/Source/Core/fighting_dynamic_hitboxes.hpp"
#include <string>

namespace mtb::defense {
inline constexpr Node learned[]={
#include "defense_tree.inc"
};
}
namespace mtb::sparring {
using Positions=std::array<scene2d::Bounds,2>;
using Pad=input::GamepadState;
constexpr unsigned strike=0x1000;
constexpr unsigned guard=0x2000;
constexpr double reach=60;
constexpr double frame_seconds=martial::dt;

struct Keyboard {
    bool left=false,right=false,attack=false,block=false;
    unsigned technique=0;
    Pad combine(Pad pad)const{
        if(!pad.connected)pad={};
        if(left||right)pad.lx=double(right)-double(left);
        if(attack)pad.buttons|=strike;
        if(technique>1 && technique<std::size(martial::moves))pad.buttons|=martial::moves[technique].button;
        if(block)pad.buttons|=guard;
        pad.connected=true;
        if(pad.buttons&guard)pad.buttons&=~martial::attacks;
        return pad;
    }
};

// The policy sees stage geometry, health and visible attack animations.
// It never reads the opponent's pending inputs or writes to a physical pad.
class Opponent {
    lab::Model model_=lab::bundled(lab::Task::Combat);
    int recovery_=0;
    bool previous_attack_=false;
    int next_=0;
    unsigned count_=0;
    Pad held_{};
    bool blocked_=false,launched_=false,counter_pending_=false;
    unsigned blocks_=0,counters_=0;
    bool defense_=true;
public:
    bool custom=false;
    bool defense_enabled()const{return defense_;}
    void set_defense(bool enabled){defense_=enabled;reset();}
    unsigned blocks()const{return blocks_;}
    unsigned counters()const{return counters_;}
    void observe_damage(const fighting::MatchRuntime& match,bool hurt_player,bool hurt_bot){
        const auto h=match.roster().active_health(2);
        if(hurt_bot&&h&&h->blocking){
            ++blocks_;
            blocked_=true;
        }
        if(counter_pending_&&hurt_player){
            const auto player=match.roster().active_health(1);
            if(!player||!player->blocking)++counters_;
            counter_pending_=false;
        }
        if(!match.attacking(2))counter_pending_=false;
    }
    void load(const std::filesystem::path& directory){
        const auto path=directory/"active-combat.mtb";
        const bool found=!directory.empty() && std::filesystem::exists(path);
        model_=found?lab::Model::load(lab::Task::Combat,path):lab::bundled(lab::Task::Combat);
        custom=found;
        reset();
    }
    void reset(){
        blocked_=launched_=counter_pending_=false;
        blocks_=counters_=0;
        count_=0;recovery_=next_=0;
        previous_attack_=false;
        held_={};
    }
    Pad choose(const fighting::MatchRuntime& match,const Positions& positions){
        const auto p1=match.roster().active_health(1);
        const auto p2=match.roster().active_health(2);
        if(!p1||!p2||match.roster().round().state()!=fighting::RoundState::Fighting)return {};
        const bool attacking=match.attacking(1);
        const bool windup=attacking&&!previous_attack_;
        previous_attack_=attacking;
        if(recovery_>0)--recovery_;
        // Do not wait for the slower neutral policy while an attack is visible.
        // Contact is observed after each tick. P1 input is never an observation.
        if(!attacking||match.move_age(1)==1)blocked_=launched_=false;
        if(defense_&&attacking){
            const auto state=defense::observe(match,positions,blocked_);
            if(!launched_&&(blocked_||state[defense::ActiveLeft]>0)){
                next_=0;held_={};held_.connected=true;
                if(match.attacking(2))return held_;
                const auto action=defense::predict(defense::learned,state);
                if(defense::counter(action)){
                    if(!blocked_)return held_;
                    launched_=counter_pending_=true;
                    recovery_=60;
                }
                return defense::pad(action,positions);
            }
        }
        held_.buttons&=~martial::attacks; // a command is a press, never a latched button
        if(next_>0 && !windup){--next_;return held_;}
        next_=11;
        const bool to_right=positions[0].x>positions[1].x;
        const auto& left=positions[to_right?1:0];
        const auto& right=positions[to_right?0:1];
        const double distance=std::max(0.,right.x-left.x-left.width);
        // Map the preview's 60-unit strike reach to the training drill's 1.5 m.
        const auto observation=lab::duel_state(std::clamp(1.5*distance/reach,.75,5.),
            windup?1:6,(recovery_+11)/12,p2->hp/10,p1->hp/10);
        const auto scores=model_.predict(observation);
        const auto action=std::max_element(scores.begin(),scores.end())-scores.begin();
        held_={};
        held_.connected=true;
        if(match.attacking(2))return held_;
        if(action==1){
            held_.buttons=guard;
        }else if(action==2 && distance<reach && !recovery_){
            // The network decides when to attack. Choose a follow-up
            // technique by spacing after the opening jab.
            const unsigned id=(!count_ || count_%3==0)?1u:distance<38?3u:count_%2?2u:5u;
            ++count_;
            held_.buttons=martial::moves[id].button;
            recovery_=60;
        }else if(distance>reach*.65){
            held_.lx=to_right?1.:-1.;
        }
        return held_;
    }
};

class Bout {
    fighting::MatchRuntime& match_;
    Positions& positions_;
    Opponent opponent_;
    double debt_=0;
    std::uint64_t frame_=0;
    std::array<Pad,2> pads_{};
    double travel_[2]{},walking_[2]{};
    // Impulse response of a critically damped spring, evaluated analytically
    // at each fixed step. Never feed cosmetic displacement into collision.
    struct Reaction {
        double offset=0,velocity=0;
        void step(unsigned damage){
            constexpr double rate=17.;
            velocity+=std::min(10.,double(damage)*.072);
            const double b=velocity+rate*offset;
            const double decay=std::exp(-rate*frame_seconds);
            offset=(offset+b*frame_seconds)*decay;
            velocity=(velocity-rate*b*frame_seconds)*decay;
        }
    } reaction_[2];
    unsigned hp(unsigned team)const{
        const auto* h=match_.roster().active_health(team);
        return h?h->hp:0;
    }
    void tick(const Pad& player){
        pads_={player,opponent_.choose(match_,positions_)};
        const auto old=positions_;
        const unsigned before[]{hp(1),hp(2)};
        martial::step(match_,positions_,++frame_,pads_);
        opponent_.observe_damage(match_,hp(1)<before[0],hp(2)<before[1]);
        for(int i=0;i<2;++i){
            const unsigned after=hp(i+1);
            reaction_[i].step(before[i]>after?before[i]-after:0);
            const double dx=positions_[i].x-old[i].x;
            travel_[i]+=dx;
            walking_[i]+=(double(std::abs(dx)>.001)-walking_[i])*.18;
        }
    }
public:
    Keyboard keys{};
    bool paused=true;
    Bout(fighting::MatchRuntime& match,Positions& positions):match_(match),positions_(positions){}
    void start(const std::filesystem::path& directory){
        opponent_.load(directory);
        restart();
    }
    void restart(){
        fighting::MatchRuntime fresh;
        fresh.reset(fighting::TeamSize::Solo,1000,true);
        martial::install(fresh);
        for(int i=0;i<2;++i){travel_[i]=walking_[i]=0;reaction_[i]={};}
        match_=std::move(fresh);
        positions_={{{100,0,40,100},{500,0,40,100}}};
        opponent_.reset();
        frame_=0;
        pads_={};
        pause();
    }
    void pause(){paused=true;keys={};debt_=0;}
    std::uint64_t frames()const{return frame_;}
    bool custom()const{return opponent_.custom;}
    bool defense_enabled()const{return opponent_.defense_enabled();}
    void set_defense(bool enabled){opponent_.set_defense(enabled);restart();}
    unsigned blocks()const{return opponent_.blocks();}
    unsigned counters()const{return opponent_.counters();}
    bool finished()const{return match_.roster().round().state()!=fighting::RoundState::Fighting;}
    bool moving(unsigned i)const{return !paused&&!finished()&&i<2&&std::abs(pads_[i].lx)>.15;}
    double recoil(unsigned i)const{return reaction_[i].offset;}
    double travel(unsigned i)const{return travel_[i];}
    double walking(unsigned i)const{return walking_[i];}
    const Positions& positions()const{return positions_;}
    const fighting::MatchRuntime& match()const{return match_;}
    void advance(double elapsed,const Pad& physical){
        if(paused||finished()||!std::isfinite(elapsed)||elapsed<=0)return;
        debt_+=std::min(.08,elapsed);
        const auto player=keys.combine(physical);
        while(debt_+1e-10>=frame_seconds&&!finished()){
            debt_-=frame_seconds;
            tick(player);
        }
    }
};
} // namespace mtb::sparring
