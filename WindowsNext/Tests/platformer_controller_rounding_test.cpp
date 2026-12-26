// platformer::advance_with_collision at fractional stage coordinates.
// Before the fix a stop against a face was computed as a distance,
// old+(face-old-extent), which can round one step past the face. The next
// frame then judged the body as already past that face and ignored the solid:
// a player landing on a floor at a fractional height dropped through it, and a
// player stopped by a wall walked through it a frame later. Integer stages
// behaved, so the plain controller test never saw it.
#include "../Source/Core/platformer_controller.hpp"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace mtb::platformer;
using mtb::scene2d::Bounds;

namespace {
int failures=0;
void check(bool ok,const char* what){
    if(!ok){++failures;std::fprintf(stderr,"platformer_controller_rounding_test: %s\n",what);}
}
bool overlaps(const Motion& m,double w,double h,const Bounds& b){
    return m.x<b.x+b.width&&m.x+w>b.x&&m.y<b.y+b.height&&m.y+h>b.y;
}
bool clear_of_all(const Motion& m,double w,double h,const std::vector<Bounds>& solids){
    for(const auto& b:solids)if(overlaps(m,w,h,b))return false;
    return true;
}
} // namespace

int main(){
    const double dt=1.0/60.0;
    Tuning tuning;

    // 1. Random fractional stages: a row of touching floor tiles ending in a
    //    wall. Drop the player onto it and run right for a minute.
    {
        std::mt19937_64 rng(7);
        std::uniform_real_distribution<double> u(0,1);
        unsigned stages=0,entered=0,fell=0,through=0,short_of_wall=0,ungrounded=0;
        for(int c=0;c<3000;++c){
            const double gy=100+u(rng)*300,gx=u(rng)*200,w=8+u(rng)*40,h=10+u(rng)*50,tile=3+u(rng)*25;
            Motion m;m.x=gx+5;m.y=gy-h-u(rng)*30;
            const double wall_x=gx+10*tile;
            if(wall_x<m.x+w+1)continue;
            ++stages;
            std::vector<Bounds> solids;
            for(int i=0;i<10;++i)solids.push_back({gx+i*tile,gy,tile,40});
            solids.push_back({wall_x,gy-200,30,240});
            bool in=false,landed=false;
            for(int f=0;f<3600;++f){
                if(!advance_with_collision(m,tuning,{1,false,false},dt,w,h,solids)){check(false,"a valid step was refused");break;}
                if(!clear_of_all(m,w,h,solids)&&!in){in=true;++entered;}
                if(m.grounded)landed=true;
                else if(landed&&!in){++ungrounded;landed=false;}
                if(m.y>gy+40){++fell;break;}
            }
            if(m.x+w>wall_x)++through;
            else if(m.y<=gy&&wall_x-(m.x+w)>1e-6)++short_of_wall;
        }
        check(stages>2500,"enough random stages ran");
        check(entered==0,"the body never ends a step inside a floor tile or the wall");
        check(fell==0,"the body never falls through a fractional floor");
        check(through==0,"the body never passes the wall");
        check(short_of_wall==0,"the body ends flush with the wall, not short of it");
        check(ungrounded==0,"once landed, the body stays grounded across tile seams");
        if(entered||fell||through||short_of_wall||ungrounded)
            std::fprintf(stderr,"  stages %u entered %u fell %u through %u short %u ungrounded %u\n",
                         stages,entered,fell,through,short_of_wall,ungrounded);
    }

    // 2. A reproduced case: land on ground at y=235.7496 and stand for ten
    //    seconds. The body must stay on top, grounded, every frame.
    {
        const double w=13.3,h=27.1;
        std::vector<Bounds> solids{{-50,235.7496,400,30}};
        Motion m;m.x=20.17;m.y=150.03;
        bool landed=false,sank=false,dropped=false;
        for(int f=0;f<600;++f){
            advance_with_collision(m,tuning,{0,false,false},dt,w,h,solids);
            if(m.grounded)landed=true;
            if(m.y+h>235.7496)sank=true;
            if(landed&&!m.grounded)dropped=true;
        }
        check(landed,"the body lands on the fractional floor");
        check(!sank,"the body never sinks into the fractional floor");
        check(!dropped,"standing still on the floor stays grounded");
        check(std::abs(m.y+h-235.7496)<1e-9,"the body rests on the floor top");
    }

    // 3. A body that already grazes a face by rounding (an ulp inside it) is
    //    stopped at that face, not let through.
    {
        const double w=10.1;
        const double face=50.3;
        std::vector<Bounds> solids{{face,-100,10,200}};
        Motion m;m.y=0;m.x=std::nextafter(face-w,HUGE_VAL);
        while(m.x+w<=face)m.x=std::nextafter(m.x,HUGE_VAL);
        for(int f=0;f<60;++f)advance_with_collision(m,tuning,{1,false,false},dt,w,20,solids);
        check(m.x+w<=face+1e-6,"a grazing body moving right is held at the wall");

        Motion l;l.y=0;l.x=std::nextafter(face+10,-HUGE_VAL);
        for(int f=0;f<60;++f)advance_with_collision(l,tuning,{-1,false,false},dt,w,20,solids);
        check(l.x>=face+10-1e-6,"a grazing body moving left is held at the wall");

        // Grazing a floor top: it lands instead of dropping through.
        std::vector<Bounds> floor{{-100,face,400,20}};
        Motion d;d.x=0;d.y=std::nextafter(face-20.0,HUGE_VAL);
        while(d.y+20.0<=face)d.y=std::nextafter(d.y,HUGE_VAL);
        for(int f=0;f<60;++f)advance_with_collision(d,tuning,{0,false,false},dt,10,20,floor);
        check(d.grounded&&d.y+20<=face+1e-6,"a body grazing a floor top lands on it");
    }

    // 4. Jumping into a fractional ceiling stops under it and falls back.
    {
        const double w=11.7,h=23.3,ceil_bottom=70.123456789;
        std::vector<Bounds> solids{{-50,ceil_bottom-20,300,20},{-50,140.987654321,300,20}};
        Motion m;m.x=10.01;m.y=140.987654321-h;m.grounded=true;
        bool hit=false,inside=false;
        for(int f=0;f<240;++f){
            Input in{0,f==0,false};
            advance_with_collision(m,tuning,in,dt,w,h,solids);
            if(!clear_of_all(m,w,h,solids))inside=true;
            if(std::abs(m.y-ceil_bottom)<1e-9)hit=true;
        }
        check(!inside,"jumping never ends inside the ceiling or the floor");
        check(m.grounded,"the body comes back down to the floor");
        (void)hit;
    }

    // 5. Integer stages are unchanged: flush stops and landings are exact.
    {
        std::vector<Bounds> solids{{-100,100,400,20},{50,0,10,80}};
        Motion m;m.x=40;m.y=0;
        advance_with_collision(m,tuning,{1,false,false},.1,10,20,solids);
        check(m.x==40,"a body flush with a wall stays at x=40");
        m.x=0;m.y=80;m.vy=10;
        advance_with_collision(m,tuning,{0,false,false},.1,10,20,solids);
        check(m.grounded&&m.y==80&&m.vy==0,"an integer landing is exact");
        Motion free;free.x=200;free.y=0;free.vx=7;
        const Motion before=free;
        advance_with_collision(free,tuning,{1,false,false},dt,10,20,solids);
        Motion expect=before;step(expect,tuning,{1,false,false},dt);
        check(free.x==expect.x&&free.y==expect.y,"an unobstructed move goes exactly where asked");
    }

    // 6. Landing fires the land event once per landing.
    {
        mtb::audio::GameplayAudioEvents events;
        unsigned lands=0;
        std::vector<Bounds> solids{{-50,100.37,300,20}};
        Motion m;m.x=3.3;m.y=40.1;
        for(int f=0;f<300;++f){
            const bool was=m.grounded;
            advance_with_collision(m,tuning,{0,false,false},dt,9.9,19.9,solids,&events);
            if(!was&&m.grounded)++lands;
        }
        check(lands==1,"one landing, one land event, standing after that");
    }

    if(failures){std::fprintf(stderr,"platformer_controller_rounding_test: %d failed\n",failures);return 1;}
    std::puts("platformer_controller_rounding_test: all checks passed");
    return 0;
}
