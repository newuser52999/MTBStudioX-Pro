#include "../Source/AppShell/stage_raster.hpp"
#include "../Source/AppShell/stage_master.hpp"
#ifdef _WIN32
#include "../Source/AppShell/trace_compute.hpp"
#endif
#include <iostream>
using namespace mtb;
using namespace mtb::studio;
#define CHECK(expr) do{if(!(expr)){std::cerr<<"Failed "<<#expr<<" at "<<__LINE__<<"\n";return 1;}}while(false)
int main(){
    for(unsigned id=1;id<std::size(martial::moves);++id){
        const auto move=martial::moves[id];
        for(int test=0;test<3;++test){
            fighting::MatchRuntime match;
            CHECK(match.reset(fighting::TeamSize::Solo));
            martial::install(match);
            martial::Bounds boxes{{{120,0,40,100},{160+move.reach+(test==2?1:-1),0,40,100}}};
            std::array<sparring::Pad,2> pads{};
            pads[0].connected=pads[1].connected=true;
            if(test==1)pads[1].buttons=martial::guard;
            for(unsigned i=0;i<move.duration;++i){
                pads[0].buttons=i?0:move.button;
                martial::step(match,boxes,i+1,pads);
                if(!i)CHECK(match.move_id(1)==id);
                if(i<move.begin)CHECK(match.roster().active_health(2)->hp==1000);
                Pose p{};p.technique=id;p.age=i;
                const auto r=pose(p);
                for(int leg=0;leg<2;++leg){
                    CHECK(std::abs(length(r.legs[leg].joint-r.hips[leg])-.461f)<.0001f);
                    CHECK(std::abs(length(r.legs[leg].end-r.legs[leg].joint)-.453f)<.0001f);
                    CHECK(std::abs(length(r.arms[leg].joint-r.shoulders[leg])-.327f)<.0001f);
                    CHECK(std::abs(length(r.arms[leg].end-r.arms[leg].joint)-.344f)<.0001f);
                }
                if(i==move.begin&&id==martial::palm)
                    for(int arm=0;arm<2;++arm)CHECK(r.arms[arm].end.y-r.shoulders[arm].y>.56f);
                if(i==move.begin&&(id==2||id==4||id==5))
                    CHECK(std::max(r.legs[0].end.z,r.legs[1].end.z)>.75f);
            }
            auto hp=match.roster().active_health(2)->hp;
            const unsigned guarded=move.guard_break_damage?move.guard_break_damage:move.damage/4;
            CHECK(hp==1000-(test==2?0:test==1?guarded:move.damage));
            CHECK(!match.attacking(1));
        }
    }
    fighting::MatchRuntime m;
    sparring::Positions pos{};
    sparring::Bout bout(m,pos);
    bout.start({});bout.paused=false;bout.keys.right=true;
    for(int i=0;i<60;++i)bout.advance(1./60,{});
    const auto x=pos[0].x;
    bout.restart();bout.paused=false;bout.keys.right=true;
    for(int i=0;i<120;++i)bout.advance(martial::dt,{});
    CHECK(pos[0].x==x&&bout.frames()==120);
    for(float dir:{-1.f,1.f}){
        Pose stance{};stance.walking=1;stance.facing=dir;
        auto pivot=pose(stance).legs[0].end;
        for(int i=1;i<=72;++i){
            stance.travel=i*.01f*dir;stance.root.y=stance.travel;
            CHECK(length(pose(stance).legs[0].end-pivot)<.0001f);
        }
    }
    bout.restart();bout.paused=false;
    pos[0].x=200;pos[1].x=260;
    bout.keys.attack=true;
    for(int i=0;i<10;++i)bout.advance(martial::dt,{});
    CHECK(bout.recoil(1)>0);
    bout.keys.attack=false;pos[0].x=0;pos[1].x=500;
    for(int i=0;i<100;++i)bout.advance(martial::dt,{});
    CHECK(bout.recoil(1)<.0001);
    World world;
    world.jump=true;
    world.tick(Mode::Platformer,0);
    CHECK(world.hero.y<0&&!world.hero.grounded);
    for(int i=0;i<150;++i)world.tick(Mode::Platformer,0);
    CHECK(world.hero.grounded&&std::abs(world.hero.y+World::top(0))<.001);
    for(int i=0;i<460;++i)world.tick(Mode::TransportTycoon,0);
    CHECK(!world.city.world().vehicles().empty());
    preview::Session nav(lab::Task::Npc,lab::demo_seed,{});
    nav.paused=false;nav.keys.right=true;nav.advance(.05,{});
    CHECK(nav.nav.travel[0]>0&&nav.nav.walk[0]>0);
#ifdef _WIN32
    trace::Compute gpu;
    CHECK(gpu.open(true));
#endif
    Scene s;
    Raster raster;
    for(auto mode:{Mode::Fighting,Mode::Platformer,Mode::TransportTycoon,Mode::SurvivalHorror}){
        compose(s,mode,&bout,world,&nav,128,72,0,0,true);
        CHECK(s.faces.size()>4000&&!s.nodes.empty());
        illuminate(s,nullptr,{0,s.camera.eyeY,mode==Mode::Platformer?3.f:1.72f});
        CHECK(s.camera.probeWeight>0&&length(s.camera.upper)>0);
        std::vector<Pixel> out;
        raster.draw(s,nullptr,out);
        CHECK(out.size()==128*72&&out.front()!=out.back());
        Kernel k(s,nullptr);
        auto f=s.faces[0];
        V n(0,0,1),one(1,1,1),zero(0,0,0);
        f.material=Material{.22f,.8f}.encode();
        auto shiny=k.surfaceLight(f,n,n,n,one,zero);
        f.material=Material{.9f,.8f}.encode();
        CHECK(length(shiny)>length(k.surfaceLight(f,n,n,n,one,zero)));
        std::cout<<s.camera.stage<<"   "<<s.faces.size()<<" triangles\n";
#ifdef _WIN32
        CHECK(gpu.run(s,{},out));
        double error=0;
        for(unsigned i=0;i<out.size();++i){
            auto reference=k.renderPixel(i%128,i/128);
            for(int j:{0,8,16})error+=std::abs(int((reference>>j)&255)-int((out[i]>>j)&255));
        }
        std::cout<<"WARP mean absolute channel error "<<error/(3*out.size())<<'\n';
        CHECK(error/(3*out.size())<3);
#endif
    }
    const auto path=std::filesystem::temp_directory_path()/("mtb-master-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    Master master;
    CHECK(master.start(s,{},path,16,9)&&!master.start(s,{},path,16,9));
    CHECK(master.finish()&&master.percent()==100);
    CHECK(std::filesystem::file_size(path/"Master.bmp")==54+96*54*4);
    CHECK(std::filesystem::file_size(path/"Playback.bmp")==54+16*9*4);
    CHECK(master.start(s,{},path,16,9)&&!master.finish());
    std::filesystem::remove(path/"Master.bmp");std::filesystem::remove(path/"Playback.bmp");
    std::filesystem::remove(path);
    CHECK(master.start(s,{},path));master.cancel();
    CHECK(!master.active()&&!std::filesystem::exists(path));
}
