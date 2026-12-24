#pragma once
#include "stage_models.hpp"
#include "../../../studio_pipeline/game_preview.hpp"
#include "../Core/platformer_motion.hpp"
#include "../Core/sim_make_runtime.hpp"
#include "../Core/sim_make_engine_registry.hpp"

namespace mtb::studio {
using Mode=sim_make::EngineId;
struct World {
    platformer::Motion hero;
    transport::SimMakeRuntime city;
    float travel=0,facing=1,pan=0;
    std::uint64_t ticks=0;
    bool jump=false,dash=false;
    World(){
        hero.grounded=true;hero.has_double_jump=true;
        auto& road=city.world();
        road.add_node({1,-12,0,0});road.add_node({2,12,0,0});
        road.add_road({1,1,2,24,4,2,true});
        city.transit().add_line(road,{1,1,2,2.5,0,3.2,40,true});
        city.transit().add_line(road,{2,2,1,3.5,0,2.6,32,true});
        // Establish the staggered service before the first paused frame.
        for(int i=0;i<440;++i)city.advance_frame(martial::dt);
    }
    static float platform(int i){return float(i)*2.65f;}
    static float top(int i){return .72f+float((i+3)%3)*.64f;}
    void tick(Mode mode,double move){
        ++ticks;
        if(mode==Mode::TransportTycoon){
            pan=std::clamp(pan+float(move)*.043f,-7.f,7.f);
            city.advance_frame(martial::dt);
        }else if(mode==Mode::Platformer){
            const double before=hero.x,oldY=hero.y;
            platformer::step(hero,{}, {move,jump,dash},martial::dt);
            jump=dash=false;
            hero.x=std::clamp(hero.x,-9.,9.);
            travel+=float(hero.x-before);
            if(std::abs(hero.vx)>.01)facing=hero.vx>0?1.f:-1.f;
            double ground=0;
            for(int i=-3;i<=3;++i)if(std::abs(hero.x-platform(i))<1.06&&oldY<=-top(i)+.00001)
                ground=-top(i);
            hero.grounded=hero.vy>=0&&hero.y>=ground;
            if(hero.grounded){hero.y=ground;hero.vy=0;}
        }
    }
};

inline void lantern(Mesh& m,V pos){
    m.tube(pos+V(0,0,.16f),pos+V(0,0,.65f),.009f,.009f,0x342525,Metal,1,5);
    m.tube(pos-V(0,0,.16f),pos+V(0,0,.16f),.116f,.116f,0xff642b,Light);
    for(float z:{-.16f,-.094f,.094f,.16f})
        m.tube(pos+V(0,0,z),pos+V(0,0,z+.015f),.123f,.123f,0x623221,Metal);
    m.tube(pos-V(0,0,.16f),pos-V(0,0,.26f),.035f,.019f,0xd38a36,Metal);
}
inline void gallery(Mesh& m,bool ruins){
    const Pixel timber=ruins?0x344f5a:0x9b3121;
    constexpr Pixel trim=0xcf9653,black=0x22212b;
    for(int i=-5;i<=5;++i){
        float y=i*2.4f;
        m.tube({3,y,0},{3,y,4.58f},.156f,.123f,timber,Lacquer,1,12);
        for(float z:{.05f,.32f,1.01f,3.36f,3.52f})
            m.tube({3,y,z},{3,y,z+.049f},.174f,.174f,trim,Metal,1,12);
        m.box({3,y,.12f},{.42f,.42f,.24f},black);
        m.box({3,y,3.45f},{1.15f,.7f,.19f},timber);
        m.box({3,y,3.61f},{1.42f,1.18f,.11f},black);
        if(i%2==0)lantern(m,{2.42f,y,2.97f});
        if(ruins){
            m.box({4.8f,y,.75f},{1.7f,1.5f,1.5f},0x282935);
            continue;
        }
        for(int j=0;j<7;++j)m.box({3.1f,y+.3f*(j+1),.41f},{.05f,.05f,.78f},timber);
    }
    for(float z:{.15f,.68f,.86f,3.38f,3.78f,4.21f}){
        m.box({3.1f,0,z},{.17f,26,.08f},timber,Lacquer);
        m.box({3.f,0,z+.042f},{.03f,26,.013f},trim,Metal);
    }
    for(float side:{-1.f,1.f}){
        m.box({side*1.74f,0,.009f},{.028f,22,.014f},trim,Metal);
        for(int i=-10;i<=10;++i)
            m.box({side*1.88f,float(i),.011f},{.16f,.05f,.012f},trim,Metal);
    }
}
inline void skyline(Mesh& m,const World& world){
    for(int i=-10;i<=10;++i){
        float y=float(i)*2.f;
        const int levels=3+(i*i+17*i+300)%8;
        const float h=levels*.72f;
        m.box({4,y,h*.5f},{2,1.88f,h},0x233044,Stone);
        m.box({4,y,h},{2.1f,2,.14f},0xb98755,Metal);
        for(int j=0;j<levels;++j){
            m.box({2.99f,y,.34f+j*.72f},{.07f,1.65f,.38f},(i+j)%4?0x245272:0xffad53,(i+j)%4?Glass:Light);
            for(float k:{-.46f,0.f,.46f})m.box({2.94f,y+k,.34f+j*.72f},{.05f,.032f,.42f},0x182336);
        }
        m.box({0,y,.008f},{.049f,1,.012f},0xe6ae44);
    }
    for(const auto& car:world.city.world().vehicles()){
        if(!car.active)continue;
        V p(car.route.front()==1?-.65f:.65f,float(car.x),0);
        m.box(p+V(0,0,.48f),{.74f,2.65f,.7f},car.id%2?0x00a596:0xf55324,Paint);
        m.box(p+V(0,0,.82f),{.745f,2.42f,.55f},0x18334b,Glass);
        m.box(p+V(0,0,1.12f),{.81f,2.69f,.095f},0xc9d9de,Metal);
        for(int j=-3;j<=3;++j)m.box(p+V(-.38f,j*.35f,.82f),{.05f,.033f,.52f},0x212631);
        for(float side:{-1.f,1.f}){
            m.tube(p+V(-.41f,side*.89f,.18f),p+V(.41f,side*.89f,.18f),.18f,.18f,0x101520);
            m.box(p+V(0,side*1.33f,.39f),{.65f,.027f,.063f},0xffb043,Light);
        }
    }
}
inline void compose(Scene& scene,Mode mode,const sparring::Bout* bout,const World& world,
                    const preview::Session* navigation,unsigned w,unsigned h,unsigned skyW,unsigned skyH,bool detail,bool build=true){
    scene.faces.clear();scene.nodes.clear();scene.camera={};
    auto& c=scene.camera;
    c.width=w;c.height=h;c.skyWidth=skyW;c.skyHeight=skyH;
    c.stage=unsigned(mode)+1;c.cs=1;c.eyeZ=1.26f;c.eyeX=-4.4f;
    c.focal=w*.84f;c.horizon=h*.42f;c.samples=1;
    Mesh m{scene,detail?16:8};
    if(mode==Mode::Fighting){
        if(!bout)throw std::invalid_argument("fighter state");
        const auto a=duelist(*bout,0),b=duelist(*bout,1);
        c.eyeY=(a.root.y+b.root.y)*.5f;
        c.eyeX=-std::max(4.23f,(std::abs(a.root.y-b.root.y)+2.f)*1.04f);
        c.eyeZ=1.26f+(-c.eyeX-4.23f)*.17f;
        gallery(m,false);warrior(m,a,false);warrior(m,b,true);
    }else if(mode==Mode::Platformer){
        c.eyeY=float(world.hero.x);c.eyeZ=2.f+float(-world.hero.y)*.72f;c.eyeX=-8.8f;c.horizon=h*.47f;
        gallery(m,true);
        for(int i=-3;i<=3;++i){
            float y=World::platform(i),z=World::top(i);
            const float lane=z>float(-world.hero.y)+.01f?1.1f:0.f;
            m.box({lane,y,z-.15f},{1.52f,2.12f,.30f},0x354b5e,Stone);
            m.box({lane-.77f,y,z-.10f},{.041f,1.91f,.034f},0x19ffac,Light);
        }
        Pose a{{0,c.eyeY,float(-world.hero.y)},world.facing,world.travel,
            std::min(1.f,float(std::abs(world.hero.vx)*.22)),float(world.ticks)/120};
        a.air=!world.hero.grounded;
        warrior(m,a,false);
    }else if(mode==Mode::SurvivalHorror){
        if(!navigation)throw std::invalid_argument("navigation state");
        const auto& nav=navigation->nav;
        c.eyeX=-std::max(9.f,4.f+float(std::abs(nav.player.y-nav.npc.y)+3)*.98f);
        c.eyeZ=1.7f;c.eyeY=float(nav.npc.y+nav.player.y)*.5f;
        for(int i=0;i<=8;++i){
            float y=2.f*i;
            m.box({4.15f,y,1.7f},{.29f,2.02f,3.4f},0x263448);
            m.box({3.94f,y,1.7f},{.22f,.14f,3.4f},0x776657,Metal);
            m.box({3.96f,y+1,2.67f},{.16f,1.57f,.067f},i%2?0xff351c:0x25ddee,Light);
        }
        for(auto wall:nav.walls){
            V p(float(wall.x+wall.width*.5),float(wall.y+.1),.36f);
            m.box(p,{float(wall.width),.21f,.72f},0x675b4c,Metal);
            m.box(p+V(0,0,.36f),{float(wall.width),.22f,.045f},0xff750c,Light);
        }
        for(int i=0;i<2;++i){
            const auto& actor=i?nav.npc:nav.player;
            Pose a{{float(actor.x),float(actor.y),0},1,float(nav.travel[i]),float(nav.walk[i]),float(navigation->ticks)/120};
            a.yaw=float(nav.heading[i]);
            warrior(m,a,i!=0);
        }
        m.tube({float(nav.target.x),float(nav.target.y),0},{float(nav.target.x),float(nav.target.y),.03f},.25f,.25f,0x36ffae,Light);
    }else{
        c.eyeX=-10.f;c.eyeZ=2.45f;c.eyeY=world.pan;c.horizon=h*.41f;
        skyline(m,world);
    }
    if(build)scene.build();
}
}
