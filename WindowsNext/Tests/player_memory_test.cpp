#include "../../studio_pipeline/sparring.hpp"
#include <iostream>
#include <sstream>
#include <chrono>

using namespace mtb;
namespace fs=std::filesystem;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed "<<#x<<" at "<<__LINE__<<'\n';return 1;}}while(false)

static void teach(sparring::Bout& bout,bool pad){
    bout.restart();bout.paused=false;
    // Block a committed opener and punish its recovery. No direct changes
    // to health, game state or the evidence counters.
    int due=-1;
    for(int t=0;t<250&&!bout.finished();++t){
        const auto& m=bout.match();
        bout.keys={};
        const auto id=martial::current(m,2);
        const bool block=id&&m.move_age(2)<=martial::moves[id].begin;
        sparring::Pad physical{};
        physical.connected=pad;
        if(pad){
            physical.lx=bout.positions()[1].x-bout.positions()[0].x>78?1.:0.;
            physical.buttons=t==due?sparring::strike:block?sparring::guard:0;
        }else{
            bout.keys.right=bout.positions()[1].x-bout.positions()[0].x>78;
            bout.keys.block=block&&t!=due;
            bout.keys.attack=t==due;
        }
        const auto hp=m.roster().active_health(1)->hp;
        bout.advance(martial::dt,physical);
        if(m.roster().active_health(2)->hp<1000)break;
        if(m.roster().active_health(1)->hp<hp)due=t+3;
    }
}

int main(int argc,char** argv){
    if(argc!=2)return 1;
    const auto root=fs::path(argv[1])/("player-fixture-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(root));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
    const auto folder=root/"AI"/"Training",file=folder/"sparring-habits.v1";
    players::Memory memory;
    memory.open(folder);
    fighting::MatchRuntime m;
    sparring::Positions p{};
    sparring::Bout bout(m,p);
    bout.start({});bout.attach(&memory);
    for(unsigned level=0;level<4;++level){
        bout.set_difficulty(sparring::Difficulty(level));
        CHECK(!memory.get(level).events);
        bout.advance(.05,{});
        bout.paused=false;
        for(unsigned t=0;t<360;++t)bout.advance(martial::dt,{});
        CHECK(!memory.get(level).events);
        teach(bout,false);
        CHECK(memory.get(level).guard.yes==1&&memory.get(level).replies[0].yes==1);
        teach(bout,true);
        const auto& h=memory.get(level);
        CHECK(h.guard.likely(2)&&h.replies[0].likely(2));
        CHECK(players::adjust(h,pressure::Plan::Jab,true,false)==pressure::Plan::Palm);
        defense::Observation close{};
        close[defense::Gap]=140;close[defense::Remaining]=24;
        CHECK(defense::reply({},2,close,defense::Jab)==defense::Uppercut);
        CHECK(defense::reply(h,2,close,defense::Uppercut)==defense::Jab);
        const unsigned saved=h.events;
        bout.set_defense(false);teach(bout,false);
        CHECK(h.events==saved);
        bout.set_defense(true);memory.enable(false);teach(bout,true);
        CHECK(h.events==saved);
        memory.enable(true);
        CHECK(memory.flush());
        players::Memory loaded;
        loaded.open(folder);
        CHECK(loaded.enabled()&&loaded.get(level).events==saved);
        bout.attach(&loaded);bout.restart();bout.paused=false;
        bout.keys.block=true;
        for(int tick=0;tick<550&&!bout.finished();++tick)bout.advance(martial::dt,{});
        CHECK(bout.breaks()>0);
        // If opponents used to release guard on palms but now hold it,
        // the AI must eventually test the new behavior on every tier.
        loaded.learn(level,[](players::Habits& data){
            data.palmRelease={2,2};
        });
        bout.restart();bout.paused=false;bout.keys.block=true;
        for(int tick=0;tick<900&&!bout.finished();++tick)bout.advance(martial::dt,{});
        CHECK(bout.breaks()>0);
        bout.attach(&memory);
        std::cout<<"Level "<<level+1<<" keyboard and controller replies reloaded, guard broken\n";
    }
    // Use real commands outside contact range. Rush anticipation must
    // depend on completed active windows and decay with simulation time.
    {
        fighting::MatchRuntime drill;
        drill.reset(fighting::TeamSize::Solo,1000,true);
        martial::install(drill);
        auto positions=p;
        positions[0].x=100;positions[1].x=500;
        players::Exchange read;
        players::Memory local;
        unsigned completed=0;
        for(unsigned tick=1;tick<=180;++tick){
            std::array<sparring::Pad,2> pads{};
            pads[0].connected=true;
            if(tick==1||tick==31||tick==61)pads[0].buttons=sparring::strike;
            const auto previous=positions;
            auto hits=martial::step(drill,positions,tick,pads);
            read.record(local,0,drill,previous,positions,hits,false);
            if(drill.move_age(1)==martial::moves[1].end)++completed;
            if(tick<=70){
                CHECK(read.threatened(0)==(completed>=3));
                CHECK(read.threatened(1)==(completed>=2));
                CHECK(read.threatened(2)==(completed>=1));
                CHECK(read.threatened(3)==(completed>=1));
                CHECK(read.pressing()==(completed>=2));
            }
        }
        CHECK(completed==3&&!read.pressing()&&!read.threatened(3));
        CHECK(!local.get(0).events);
    }
    CHECK(fs::file_size(file)<4096);
    memory.clear(1);memory.enable(false);
    CHECK(memory.flush());
    memory.open(folder);
    CHECK(!memory.enabled()&&!memory.damaged()&&!memory.get(1).events);
    CHECK(memory.get(0).events&&memory.get(2).events&&memory.get(3).events);
    // An interrupted save leaves the previous file usable.
    auto staging=file;staging+=".writing";
    CHECK(fs::create_directory(staging));
    memory.enable(true);
    CHECK(!memory.flush()&&memory.failed());
    players::Memory previous;previous.open(folder);
    CHECK(!previous.enabled()&&!previous.damaged());
    CHECK(fs::remove(staging)&&memory.flush()&&!memory.failed());
    for(const std::string s:{"bad","MTB_SPAR_1 1 12 34 2","MTB_SPAR_1 1"}){
        std::ofstream(file,std::ios::binary)<<s;
        memory.open(folder);CHECK(memory.damaged()&&!memory.enabled());
        memory.enable(true);CHECK(!memory.flush());
        CHECK(fs::file_size(file)==s.size());
    }
    // Even the fallback from the original tree must fit the window.
    for(auto base:{defense::Jab,defense::Uppercut,defense::SideKick}){
        for(int gap=0;gap<=300;++gap)for(int ticks=0;ticks<=32;++ticks){
            defense::Observation state{};
            state[defense::Gap]=gap;state[defense::Remaining]=ticks;
            const auto action=defense::reply({},2,state,base);
            if(!defense::counter(action))continue;
            const auto& move=martial::moves[action==defense::Jab?1:action==defense::Uppercut?3:5];
            CHECK(gap<int(move.reach*4)&&ticks>int(move.begin));
        }
    }
    players::Rate changing;
    for(int i=0;i<500;++i)changing.add(true);
    CHECK(changing.likely()&&changing.n<=32);
    for(int i=0;i<64;++i)changing.add(false);
    CHECK(!changing.likely()&&changing.n<=32);
    std::cout<<"Per-tier reset, bounded adaptation, opt-out and corrupt-file preservation verified\n";
}
