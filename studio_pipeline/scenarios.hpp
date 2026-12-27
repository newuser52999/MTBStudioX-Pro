#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "../WindowsNext/Source/Core/fighting_damage.hpp"
#include "../WindowsNext/Source/Core/survival_character_motion.hpp"

namespace mtb::lab {
enum class Task { Combat=1, Racing, Npc };
using State=std::array<float,8>;
using Controls=std::array<float,3>;
constexpr double dt=1.0/120;
constexpr int repeat=12;
constexpr std::uint32_t demo_seed=271828;
inline int goal(Task task){return task==Task::Combat?4:task==Task::Racing?6:3;}
inline const char* name(Task task){return task==Task::Combat?"combat":task==Task::Racing?"racing":"npc";}

struct Random {
    std::uint32_t seed;
    double unit(){
        seed=1664525u*seed+1013904223u;
        return (seed>>8)/16777216.0;
    }
};

// Resolve one active strike using the same overlap, guard and damage rules as the editor.
inline unsigned strike(double distance, unsigned hp, unsigned damage, bool blocking){
    using namespace fighting;
    HitboxWorld boxes;
    boxes.add({1,{0,0,1.5,1},0,true,true},1,HitboxRole::Attack);
    boxes.add({2,{distance,0,0.5,1},0,true,true},2,HitboxRole::Hurt);
    sprites::AnimationController animation;
    MoveExecution move;
    move.add({1,4,1,3});
    move.start(1,animation);
    move.tick(animation);
    AttackDamage resolver;
    std::vector<DamageTarget> targets{{2,{hp,blocking}}};
    resolver.resolve(move,boxes,1,damage,targets);
    return targets[0].health.hp;
}

// Shared observation layout for the training drill and the live fighting preview.
inline State duel_state(double gap,int windup,int recovery,unsigned player,unsigned enemy){
    return {float(gap-1.5),float(windup)/10,float(windup==1),float(recovery)/5,
            float(recovery==0),float(player)/100,float(enemy)/100,float(gap<1.5)};
}

struct Duel {
    double gap;
    int windup, recovery=0;
    unsigned player=100, enemy=100;
    bool guarding=false;
    explicit Duel(Random& rng):gap(2+3*rng.unit()),windup(4+int(5*rng.unit())){}
    State observe()const{
        return duel_state(gap,windup,recovery,player,enemy);
    }
    int advance(const Controls& controls,Random& rng,int& progress){
        const auto action=std::max_element(controls.begin(),controls.end())-controls.begin();
        const bool block=action==1;
        guarding=block;
        const bool attack=action==2 && recovery==0;
        if(recovery>0)--recovery;
        for(int i=0;i<repeat;++i)
            gap=std::max(.75,gap-dt*(1.5+(action==0?3:0)));
        if(--windup==0){
            player=strike(gap,player,52,block);
            windup=5+int(4*rng.unit());
            if(!player)return -1;
        }
        if(attack){
            recovery=4;
            auto after=strike(gap,enemy,25,false);
            if(after<enemy){
                enemy=after;
                gap+=.65+.55*rng.unit();
                ++progress;
            }
        }
        return enemy?0:1;
    }
};

struct Circuit {
    double phase, amplitude, frequency;
    double x=0,y,speed,heading;
    double center(double s)const{return amplitude*std::sin(phase+s*frequency);}
    double tangent(double s)const{return std::atan(amplitude*frequency*std::cos(phase+s*frequency));}
    double limit(double s)const{return 17-6*std::abs(std::sin(phase+s*frequency));}
    explicit Circuit(Random& rng):phase(6.28*rng.unit()),amplitude(2.6+2*rng.unit()),
        frequency(.07+.035*rng.unit()),y(center(0)+rng.unit()-.5),speed(7+4*rng.unit()),heading(tangent(0)){}
    State observe()const{
        return {float((center(x)-y)/2),float(tangent(x)-heading),float(tangent(x+5)-heading),
                float(speed/16),float(limit(x)/16),float(limit(x+5)/16),
                float((center(x+5)-y)/5),float(heading)};
    }
    bool tick(const Controls& controls){
        const double steering=std::clamp(double(controls[0]),-1.,1.);
        const double pedal=std::clamp(double(controls[1]),-1.,1.);
        speed=std::clamp(speed+dt*pedal*(pedal>0?6:10),0.,20.);
        heading+=dt*speed*std::tan(steering*.35)/2.7;
        x+=dt*speed*std::cos(heading);
        y+=dt*speed*std::sin(heading);
        return std::abs(center(x)-y)<=2 && speed<=limit(x)+2.5 && std::abs(heading)<=1.4;
    }
    int advance(const Controls& controls,int& progress){
        for(int i=0;i<repeat;++i)if(!tick(controls))return -1;
        if(x>=20*(progress+1))++progress;
        return progress==6?1:0;
    }
};

struct Corridor {
    survival::ControlPolicy controls;
    survival::CameraPolicy camera;
    survival::CharacterPose pose;
    std::array<double,3> gaps;
    explicit Corridor(Random& rng){
        controls.select(survival::ControlStyle::Modern);
        pose.x=4*rng.unit()-2;
        const double side=rng.unit()<.5?-1.:1.;
        gaps={side*(1+2*rng.unit()),-side*(1+2*rng.unit()),4*rng.unit()-2};
    }
    State observe(int progress)const{
        const int target=std::min(progress,2);
        return {float((gaps[target]-pose.x)/6),float((5*(target+1)-pose.y)/5),
                float(pose.x/4),float(pose.y/15),float(gaps[target]/4),float(target)/2,
                float(pose.x<-3),float(pose.x>3)};
    }
    int advance(const Controls& action,int& progress){
        survival::ControlInput input{};
        input.move_x=action[0];
        input.move_y=action[1];
        for(int i=0;i<repeat;++i){
            const double previous=pose.y;
            if(!survival::advance_character(controls,camera,input,dt,pose))return -1;
            if(std::abs(pose.x)>4 || pose.y<0 || pose.y>16)return -1;
            for(int wall=0;wall<2;++wall){
                const double line=(wall+1)*5.;
                if((previous<line)!=(pose.y<line)){
                    if(std::abs(pose.x-gaps[wall])>.65)return -1;
                    if(wall==progress)++progress;
                }
            }
            if(progress==2 && std::hypot(pose.x-gaps[2],pose.y-15)<.38){
                ++progress;
                return 1;
            }
        }
        return 0;
    }
};

struct Episode {
    Task task;
    Random rng;
    Duel duel;
    Circuit race;
    Corridor npc;
    int decisions=0,progress=0,status=0;
    Episode(Task mode,std::uint32_t seed):task(mode),rng{seed},duel(rng),race(rng),npc(rng){}
    State observe()const{
        if(task==Task::Combat)return duel.observe();
        if(task==Task::Racing)return race.observe();
        return npc.observe(progress);
    }
    int step(const Controls& action){
        if(status)return status;
        ++decisions;
        switch(task){
            case Task::Combat:status=duel.advance(action,rng,progress);break;
            case Task::Racing:status=race.advance(action,progress);break;
            case Task::Npc:status=npc.advance(action,progress);break;
        }
        const int budget=task==Task::Combat?45:task==Task::Racing?115:85;
        if(!status && decisions>=budget)status=-1;
        return status;
    }
};
} // namespace mtb::lab
