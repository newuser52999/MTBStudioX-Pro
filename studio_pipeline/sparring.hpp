#pragma once
#include "lab_replay.hpp"
#include "player_adaptation.hpp"
#include "../WindowsNext/Source/Core/fighting_match_runtime.hpp"
#include "../WindowsNext/Source/Core/fighting_dynamic_hitboxes.hpp"
#include <string>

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
    defense::Response response_;
    pressure::Sequence sequence_;
    pressure::Reads reads_;
    players::Memory* memory_=nullptr;
    players::Exchange exchange_;
    bool spacedJab_=false;
    const players::Habits* history()const{
        return memory_&&memory_->enabled()&&defense_?&memory_->get(unsigned(level_)):nullptr;
    }
    unsigned blocks_=0,counters_=0,breaks_=0;
    bool defense_=true;
    Difficulty level_=Difficulty::Normal;
public:
    void attach(players::Memory* memory){memory_=memory;exchange_={};}
    bool custom=false;
    bool defense_enabled()const{return defense_;}
    void set_defense(bool enabled){defense_=enabled;}
    Difficulty difficulty()const{return level_;}
    void set_difficulty(Difficulty level){
        level_=level;
        defense_=true;
    }
    unsigned blocks()const{return blocks_;}
    unsigned counters()const{return counters_;}
    unsigned breaks()const{return breaks_;}
    void observe_damage(const fighting::MatchRuntime& match,const martial::Impacts& hits,
                        const Positions& old,const Positions& now){
        if(history())exchange_.record(*memory_,unsigned(level_),match,old,now,hits,response_.pending());
        reads_.trackPalm(match,hits[1]);
        if(hits[0].blocked)++blocks_;
        if(hits[1].broken)++breaks_;
        if(response_.pending()){
            if(hits[1].damage&&!hits[1].blocked)++counters_;
        }else reads_.record(hits[1]);
        response_.record(match,hits);
        sequence_.observe(hits[1]);
    }
    void load(const std::filesystem::path& directory){
        const auto path=directory/"active-combat.mtb";
        const bool found=!directory.empty() && std::filesystem::exists(path);
        model_=found?lab::Model::load(lab::Task::Combat,path):lab::bundled(lab::Task::Combat);
        custom=found;
        reset();
    }
    void reset(){
        response_={};sequence_={};reads_={};exchange_={};spacedJab_=false;
        blocks_=counters_=breaks_=0;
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
        const auto& tuning=profile(level_);
        if(defense_){
            reads_.watch(match);
            const auto* habits=history();
            const auto react=response_.choose(match,positions,tuning.timing,habits);
            if(!match.attacking(2))spacedJab_=false;
            // A jab can move at normal walking speed. Stay in reach until
            // contact, then make space for the expected reply.
            if(habits&&spacedJab_&&martial::current(match,2)==1){
                Pad step{};
                step.connected=true;
                const bool startup=match.move_age(2)<=martial::moves[1].begin;
                const double escape=habits->replies[2].likely(2)?76.:64.;
                const double target=startup?55.:escape;
                if(pressure::gap(positions)<target)step.lx=positions[0].x>positions[1].x?-1.:1.;
                return step;
            }
            if(react){
                // A visible threat overrides uncommitted plans. An attack already
                // in progress must finish normally, just as it does for P1.
                sequence_.stop();
                next_=0;held_={};
                if(react->buttons&martial::attacks)recovery_=tuning.restTicks;
                return *react;
            }
            // Anticipate another strike only in the final part of a rest.
            // A committed move and the normal response policy take priority.
            const int coverTicks=12*(1+int(level_));
            if(habits&&exchange_.pressing()&&recovery_>0&&recovery_<=coverTicks&&!match.attacking(2)){
                held_={};
                held_.connected=true;
                held_.buttons=guard;
                next_=0;
                return held_;
            }
            if(sequence_.active()){
                const auto pad=sequence_.step(match,positions);
                if(pad.buttons&martial::attacks)recovery_=tuning.restTicks;
                return pad;
            }
        }
        held_.buttons&=~martial::attacks; // a command is a press, never a latched button
        if(next_>0&&(defense_||!windup)){--next_;return held_;}
        next_=defense_?tuning.thinkTicks-1:11;
        const bool to_right=positions[0].x>positions[1].x;
        const auto& left=positions[to_right?1:0];
        const auto& right=positions[to_right?0:1];
        const double distance=std::max(0.,right.x-left.x-left.width);
        // Map the preview's 60-unit strike reach to the training drill's 1.5 m.
        const auto observation=lab::duel_state(std::clamp(1.5*distance/reach,.75,5.),
            !defense_&&windup?1:6,(recovery_+11)/12,p2->hp/10,p1->hp/10);
        const auto scores=model_.predict(observation);
        const auto action=std::max_element(scores.begin(),scores.end())-scores.begin();
        held_={};
        held_.connected=true;
        if(match.attacking(2))return held_;
        if(action==1){
            held_.buttons=guard;
        }else if(action==2 && distance<reach && !recovery_){
            // The neutral network decides when to attack. Higher levels
            // consult the rollout scores more often when choosing how.
            const auto* habits=history();
            if(habits&&exchange_.threatened(unsigned(level_))){
                ++count_;
                spacedJab_=true;
                held_.buttons=strike;
                recovery_=tuning.restTicks;
                return held_;
            }
            const bool useRead=habits&&players::exploit(unsigned(level_),count_)&&habits->guard.likely(2);
            if(defense_&&(count_%3>=3-tuning.adaptivePerThree||useRead)){
                ++count_;
                auto plan=reads_.decide(distance);
                if(habits)plan=players::adjust(*habits,plan,useRead,exchange_.heldTwice());
                sequence_.start(plan,habits&&habits->palmMiss.likely(2));
                recovery_=tuning.restTicks;
                return sequence_.step(match,positions);
            }
            const unsigned id=(!count_ || count_%3==0)?1u:distance<38?3u:count_%2?2u:5u;
            ++count_;
            held_.buttons=martial::moves[id].button;
            recovery_=defense_?tuning.restTicks:60;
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
        const auto hits=martial::step(match_,positions_,++frame_,pads_);
        opponent_.observe_damage(match_,hits,old,positions_);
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
    // Only the interactive sparring window opts in. Offline trainers and
    // benchmarks never modify a real player's profile.
    void attach(players::Memory* memory){opponent_.attach(memory);}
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
    Difficulty difficulty()const{return opponent_.difficulty();}
    void set_difficulty(Difficulty level){
        if(unsigned(level)>=std::size(profiles))return;
        opponent_.set_difficulty(level);
        restart();
    }
    unsigned breaks()const{return opponent_.breaks();}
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
