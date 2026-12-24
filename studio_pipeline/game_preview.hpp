#pragma once
#include "lab_replay.hpp"
#include "../WindowsNext/Source/Core/survival_collision.hpp"
#include "../WindowsNext/Source/Core/gamepad_mapping.hpp"
#include <string>
#include <vector>

namespace mtb::preview {
using lab::Task;
struct Input {
    bool left=false,right=false,up=false,down=false;
    static double axis(double value){
        return std::isfinite(value)&&std::abs(value)>.15?std::clamp(value,-1.,1.):0.;
    }
    lab::Controls read(const input::GamepadState& pad,bool racing)const{
        const double x=left||right?int(right)-int(left):pad.connected?axis(pad.lx):0.;
        const double y=up||down?int(up)-int(down):!pad.connected?0.:
            racing?axis(pad.rt)-axis(pad.lt):axis(pad.ly);
        return {float(x),float(y),0};
    }
};

// Three independent cars on the same road. Ghosts can pass through one another.
struct Car {
    lab::Circuit body;
    lab::Controls command{};
    int finish=0,penalties=0;
    explicit Car(const lab::Circuit& road):body(road){}
};
struct Race {
    std::array<Car,3> cars;
    bool assist=true;
    static constexpr int timeout=30*120;
    static constexpr double length=120;
    explicit Race(const lab::Circuit& road):cars{Car(road),Car(road),Car(road)}{
        cars[1].body.y=road.center(0)-.75;
        cars[2].body.y=road.center(0)+.75;
    }
    bool done()const{return cars[0].finish && cars[1].finish && cars[2].finish;}
    int place(int index)const{
        const auto& driver=cars[index];
        int result=1;
        for(const auto& other:cars){
            if(other.finish>0 && (driver.finish<=0 || other.finish<driver.finish))++result;
            else if(!other.finish && (driver.finish<0 || (!driver.finish && other.body.x>driver.body.x)))++result;
        }
        return result;
    }
    void tick(int tick,const lab::Model& model,lab::Controls player){
        for(int i=0;i<3;++i){
            auto& car=cars[i];
            if(car.finish)continue;
            auto& body=car.body;
            if((tick-1)%lab::repeat==0){
                auto view=body;
                // Offset each rival's desired line. The second takes bends more cautiously.
                view.y-=i==1?-.75:i==2?.75:0.;
                car.command=model.predict(view.observe());
                if(i==2 && car.command[1]>0)car.command[1]*=.65f;
            }
            auto drive=car.command;
            if(!i){
                drive=player;
                if(assist && !player[0])drive[0]=car.command[0];
                if(assist && body.speed>body.limit(body.x)+1)drive[1]=std::min(drive[1],-.55f);
            }
            if(!body.tick(drive)){
                // A spin, excess speed or leaving the road costs momentum.
                body.y=body.center(body.x);
                body.heading=body.tangent(body.x);
                body.speed=3;
                ++car.penalties;
                car.command={};
            }
            if(body.x>=length)car.finish=tick;
            else if(tick>=timeout)car.finish=-1;
        }
    }
};

struct Point {double x,y;};
struct Navigation {
    using Pose=survival::CharacterPose;
    static constexpr double radius=.18;
    survival::ControlPolicy controls;
    survival::CameraPolicy camera;
    std::vector<scene2d::Bounds> walls;
    std::array<double,2> gates;
    Pose player{},npc{};
    Point target{},waypoint{};
    bool follow=false,arrived=false;
    int until_decision=0;
    lab::Controls command{};
    explicit Navigation(const lab::Corridor& route):controls(route.controls),camera(route.camera),
        gates{route.gaps[0],route.gaps[1]},npc(route.pose),target{route.gaps[2],15}{
        player.x=-3;player.y=1.5;npc.y=.5;
        for(int i=0;i<2;++i){
            const double y=5.*(i+1)-.1;
            walls.push_back({-4,y,gates[i]+4-.8,.2});
            walls.push_back({gates[i]+.8,y,4-gates[i]-.8,.2});
        }
    }
    bool set_target(Point p){
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||std::abs(p.x)>4-radius||p.y<radius||p.y>16-radius)return false;
        const scene2d::Bounds box{p.x-radius,p.y-radius,2*radius,2*radius};
        for(const auto& wall:walls)if(box.intersects(wall))return false;
        follow=false;arrived=false;until_decision=0;target=p;
        return true;
    }
    void move(Pose& pose,double x,double y){
        survival::ControlInput input{};
        input.move_x=x;input.move_y=y;
        auto corner=pose;
        corner.x-=radius;corner.y-=radius;
        if(!survival::advance_with_collision(controls,camera,input,lab::dt,corner,2*radius,2*radius,walls))return;
        pose=corner;
        pose.x=std::clamp(pose.x+radius,-4+radius,4-radius);
        pose.y=std::clamp(pose.y+radius,radius,16-radius);
    }
    Point next()const{
        const int dir=target.y>=npc.y?1:-1;
        for(int i=0;i<2;++i){
            const int gate=dir>0?i:1-i;
            const double line=5.*(gate+1);
            if((line-npc.y)*dir<=-.28 || (target.y-line)*dir<-.28)continue;
            // First line up on the approach side. Inside an opening, finish crossing
            // before turning toward the next goal, even if a click changed the route.
            if(std::abs(npc.y-line)<.28){
                if(std::abs(target.y-line)<.28)return target;
                return {gates[gate],line+.55*dir};
            }
            if(std::abs(npc.x-gates[gate])>.45)return {gates[gate],line-.32*dir};
            if(std::abs(target.y-line)<.28)return target;
            return {gates[gate],line+.55*dir};
        }
        return target;
    }
    void tick(const lab::Model& model,const lab::Controls& user){
        move(player,user[0],user[1]);
        if(follow)target={player.x,player.y};
        arrived=std::hypot(target.x-npc.x,target.y-npc.y)<(follow?.62:.28);
        if(arrived){until_decision=0;return;}
        if(!until_decision){
            waypoint=next();
            // Mirror the local forward axis so a return trip uses the trained observation layout.
            const double dy=waypoint.y-npc.y;
            const int section=std::clamp(int(waypoint.y/5)-1,0,2);
            const lab::State state{float((waypoint.x-npc.x)/6),float(std::abs(dy)/5),
                float(npc.x/4),float(npc.y/15),float(waypoint.x/4),float(section)/2,
                float(npc.x<-3),float(npc.x>3)};
            command=model.predict(state);
            if(dy<0)command[1]=-command[1];
            until_decision=lab::repeat;
        }
        --until_decision;
        // The policy learned forward approaches. Near a lateral or reverse goal it can
        // alternate directions. Keep its speed but align the final steps to the waypoint.
        const double dx=waypoint.x-npc.x,dy=waypoint.y-npc.y;
        const double distance=std::hypot(dx,dy);
        if(distance>1e-6 && (distance<.9 || std::abs(dy)<.65 || dy*command[1]<0 || dx*command[0]+dy*command[1]<.55*distance)){
            const double scale=std::min(1.,std::hypot(double(command[0]),double(command[1])))/distance;
            move(npc,dx*scale,dy*scale);
            until_decision=0;
        }else move(npc,command[0],command[1]);
    }
};

class Session {
    lab::Model model_;
    double debt_=0;
public:
    Task task;
    std::uint32_t seed;
    Race race;
    Navigation nav;
    Input keys{};
    std::uint64_t ticks=0;
    bool paused=true,custom=false;
    Session(Task mode,std::uint32_t layout,const std::filesystem::path& home):
        task(mode),seed(layout),race(lab::Episode(mode,layout).race),nav(lab::Episode(mode,layout).npc){
        if(mode!=Task::Racing && mode!=Task::Npc)throw std::invalid_argument("game preview mode");
        const auto file=home/(std::string("active-")+lab::name(mode)+".mtb");
        custom=!home.empty() && std::filesystem::exists(file);
        model_=custom?lab::Model::load(mode,file):lab::bundled(mode);
    }
    bool racing()const{return task==Task::Racing;}
    bool finished()const{return racing() && race.done();}
    void pause(){keys={};paused=true;debt_=0;}
    void restart(bool next){
        if(next)++seed;
        const lab::Episode layout(task,seed);
        race=Race(layout.race);
        nav=Navigation(layout.npc);
        ticks=0;pause();
    }
    void advance(double seconds,const input::GamepadState& pad){
        if(paused || finished() || !std::isfinite(seconds) || seconds<=0)return;
        debt_+=std::min(.25,seconds)*120;
        const auto controls=keys.read(pad,racing());
        while(debt_+1e-9>=1 && !finished()){
            debt_-=1;
            if(racing())race.tick(int(++ticks),model_,controls);
            else{++ticks;nav.tick(model_,controls);}
        }
    }
};
} // namespace mtb::preview
