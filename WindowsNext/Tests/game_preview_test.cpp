#include "../Source/AppShell/game_preview_scene.hpp"
#include <iostream>
using namespace mtb;
using preview::Session;
using lab::Task;

static bool play(Session& game,int hz){
    game.paused=false;
    game.keys.up=game.racing();
    for(int i=0;i<hz*30;++i){
        game.advance(1./hz,{});
        if(game.racing()?game.finished():game.nav.arrived)return true;
    }
    return false;
}
static bool clean(const preview::Navigation& n){
    for(auto p:{n.npc,n.player}){
        for(auto& wall:n.walls)if(wall.intersects({p.x-.17999,p.y-.17999,.35998,.35998}))return false;
    }
    return true;
}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    for(unsigned seed=82300;seed<82364;++seed){
        Session race(Task::Racing,seed,{}),nav(Task::Npc,seed,{});
        race.advance(.1,{});
        if(race.ticks || !play(race,60) || !play(nav,60))return 2;
        for(const auto& car:race.race.cars)if(car.finish<=0)return 3;
        for(int hz:{30,120,144}){
            Session other(Task::Racing,seed,{}),walk(Task::Npc,seed,{});
            if(!play(other,hz)||!play(walk,hz))return 4;
            for(int i=0;i<3;++i)if(other.race.cars[i].finish!=race.race.cars[i].finish)return 5;
            if(nav.nav.npc.x!=walk.nav.npc.x || nav.nav.npc.y!=walk.nav.npc.y)return 6;
        }
        for(auto point:{preview::Point{3.4,.5},preview::Point{-3.4,14.5},preview::Point{3.1,14.5}})
            if(!nav.nav.set_target(point)||!play(nav,120)||!clean(nav.nav))return 7;
    }
    Session nav(Task::Npc,92000,{});
    lab::Random rng{210};
    for(int i=0;i<128;++i){
        for(int trip=0;trip<24;++trip){
            while(!nav.nav.set_target({7.6*rng.unit()-3.8,.2+15.6*rng.unit()})){}
            nav.paused=false;
            for(int tick=0;tick<1800 && !nav.nav.arrived;++tick){
                nav.advance(lab::dt,{});
                if(!clean(nav.nav))return 8;
            }
            if(!nav.nav.arrived)return 9;
        }
        nav.restart(true);
    }
    if(nav.nav.set_target({-3.9,5})||nav.nav.set_target({0,17}))return 10;
    nav.nav.follow=true;
    nav.paused=false;
    input::GamepadState pad{};
    pad.connected=true;pad.lx=1;
    for(int i=0;i<14;++i)nav.advance(.1,pad);
    if(nav.nav.player.x<=0||!play(nav,120))return 11;
    Session race(Task::Racing,lab::demo_seed,{});
    race.paused=false;
    race.keys.down=true;
    for(int i=0;i<300;++i)race.advance(.1,{});
    if(!race.finished()||race.race.cars[0].finish!=-1||race.race.place(0)!=3)return 12;
    race.restart(false);
    race.paused=false;race.race.assist=false;race.keys.right=true;
    for(int i=0;i<40;++i)race.advance(.1,{});
    if(!race.race.cars[0].penalties)return 13;
    race.pause();auto before=race.ticks;race.advance(.25,pad);
    if(race.keys.right || before!=race.ticks)return 14;
    sprites::Atlas sprite{16,16,1,{{0,0,16,16,100,0}}};
    shell::GamePreviewScene stage;
    for(auto* game:{&race,&nav}){
        if(!stage.build(*game,sprite,&sprite,580,240))return 15;
        auto list=sprites::character_render_commands(stage.scene,stage.actors,stage.textures);
        if(list.size()!=(game->racing()?3u:2u)||list[1].texture_id!=2)return 16;
    }
    const auto home=std::filesystem::path(argv[1])/"route-fixtures";
    std::filesystem::create_directories(home);
    for(auto mode:{Task::Racing,Task::Npc}){
        const auto path=home/(std::string("active-")+lab::name(mode)+".mtb");
        if(std::filesystem::is_symlink(path))return 17;
        {
            std::ofstream out(path);
            out<<"MTBLAB1 "<<lab::name(mode)<<"\n";
            for(int i=0;i<291;++i)out<<(i==289 && mode==Task::Racing?-1:0)<<"\n";
        }
        Session custom(mode,lab::demo_seed,home);
        const double y=custom.nav.npc.y;
        custom.paused=false;
        for(int i=0;i<25;++i)custom.advance(.1,{});
        if(!custom.custom || (custom.racing()?custom.race.cars[1].body.speed!=0:custom.nav.npc.y!=y))return 18;
        std::ofstream(path)<<"MTBLAB1 combat\n";
        try{Session bad(mode,0,home);return 19;}catch(const std::runtime_error&){}
    }
    std::cout<<"64 layouts at four rates, 3072 target clicks, gamepad, sprite projection and policies passed\n";
}
