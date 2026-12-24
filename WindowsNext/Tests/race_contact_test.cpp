#include "../../studio_pipeline/game_preview.hpp"
#include <iostream>

using namespace mtb;
using namespace mtb::preview;
static double energy(const Car& car){
    const auto v=car.velocity();
    return .5*(Car::mass*v.dot(v)+Car::inertia*car.yaw*car.yaw);
}
static void straight(Car& car,double x,double y,double speed){
    auto& b=car.body;
    b.amplitude=0;b.x=x;b.y=y;b.heading=0;b.speed=speed;
    car.slip=car.yaw=0;
}
static int physics(){
    const lab::Episode sample(lab::Task::Racing,17);
    Race race(sample.race);
    auto& a=race.cars[0];
    auto& b=race.cars[1];
    auto& c=race.cars[2];
    straight(a,0,0,18);straight(b,3.6,0,6);straight(c,20,0,10);
    const double before=energy(a)+energy(b);
    race.solve(1);
    if(contact::overlap(a,b)||a.contacts!=1||b.contacts!=1)return 1;
    if(a.body.speed>=b.body.speed||a.body.speed<=6||energy(a)+energy(b)>=before)return 2;
    if(std::abs(a.body.speed+b.body.speed-24)>1e-7)return 3;
    // Already separating. Correct the overlap without adding another impulse.
    b.body.x=a.body.x+3.65;
    const double speed=a.body.speed;
    race.solve(2);
    if(a.contacts!=1 || speed!=a.body.speed || contact::overlap(a,b))return 4;
    straight(a,0,0,14);straight(b,1,1.6,11);
    a.slip=2;b.slip=-1;
    const double side=energy(a)+energy(b);
    race.solve(24);
    if(a.contacts!=2||a.slip>=2||b.slip<=-1||std::abs(a.yaw)<.01||energy(a)+energy(b)>=side)return 5;
    straight(a,0,0,10);straight(b,0,1.7,10);
    if(contact::overlap(a,b))return 6;
    b.body.heading=.4;
    if(!contact::overlap(a,b))return 7;
    // Rail, three-car compression and contact separation must all resolve together.
    straight(a,0,3.95,10);straight(b,0,2.42,10);straight(c,0,.96,10);
    a.slip=3;
    race.solve(50);
    if(a.body.y>contact::roadHalfWidth-Car::halfWidth+1e-6 || a.body.y<3 || a.slip>0)return 8;
    if(contact::overlap(a,b).depth>1e-4||contact::overlap(b,c).depth>1e-4)return 9;
    // Finished cars are no longer obstacles.
    straight(a,0,0,14);straight(b,3.6,0,1);straight(c,18,0,8);
    b.finish=49;
    race.solve(51);
    if(a.body.speed!=14||a.body.x!=0)return 10;
    return 0;
}

static int traffic(){
    const auto model=lab::bundled(lab::Task::Racing);
    Race r(lab::Episode(lab::Task::Racing,7).race);
    auto& p=r.cars[0];
    auto& driver=r.cars[1];
    auto& other=r.cars[2];
    straight(p,8,0,6);straight(driver,0,0,16);straight(other,-6,Race::lane,20);
    other.line=Race::lane;
    r.plan(1,model);
    if(driver.passing!=0||driver.line!=-Race::lane)return 11;
    // A lane change by the lead car invalidates the chosen passing line.
    p.body.y=p.line=-Race::lane;
    r.plan(1,model);
    if(driver.line==-Race::lane||driver.passing!=0)return 12;
    straight(p,4.7,0,4);straight(other,3,Race::lane,8);
    p.line=-Race::lane;
    driver.passing=-1;driver.line=0;
    r.plan(1,model);
    if(driver.passing!=-1 || !r.must_brake(1))return 13;
    return 0;
}

static int layouts(){
    int passes=0,impacts=0;
    for(unsigned seed:{82300u,82301u,82304u,82420u,82545u,82555u,lab::demo_seed}){
        for(int mode=0;mode<3;++mode){
            Session g(lab::Task::Racing,seed,{});
            g.paused=false;g.race.assist=mode!=2;
            g.keys.up=mode!=1;g.keys.down=mode==1;
            for(int i=0;i<Race::timeout && !g.finished();++i){
                if(mode==2){
                    g.keys.left=(seed+i)/125%4==0;
                    g.keys.right=(seed+i)/125%4==2;
                }
                g.advance(lab::dt,{});
                for(int j=0;j<3;++j){
                    const auto& a=g.race.cars[j];
                    if(!std::isfinite(a.body.x+a.body.y+a.body.speed+a.slip+a.yaw))return 14;
                    for(int k=j+1;k<3;++k){
                        const auto& b=g.race.cars[k];
                        if(!a.finish && !b.finish && contact::overlap(a,b).depth>.005)return 15;
                    }
                }
            }
            if(!g.finished()||g.race.cars[1].finish<=0||g.race.cars[2].finish<=0)return 16;
            if(mode==1 && !g.race.cars[1].passes)return 17;
            if(mode==0)passes+=g.race.cars[1].passes;
            if(mode==2)impacts+=g.race.cars[0].contacts;
            g.restart(false);
            for(const auto& car:g.race.cars)
                if(car.contacts||car.passes||car.finish||car.passing!=-1||car.yaw||car.slip)return 18;
        }
    }
    if(!passes||!impacts)return 19;
    std::cout<<passes<<" AI passes in assisted races, "<<impacts<<" player contacts in weaving races\n";
    return 0;
}
int main(){
    for(auto check:{physics,traffic,layouts}){
        const int error=check();
        if(error){std::cerr<<"Race regression "<<error<<"\n";return error;}
    }
}
