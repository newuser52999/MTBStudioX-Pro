// Fixed 60 Hz steps from real frame times. StagePlay, SurvivalPlay and the
// physics bridge add each frame's time to an accumulator and step while it
// holds a whole step. Real frame times are whole clock ticks (nanoseconds from
// steady_clock, 100 ns from QueryPerformanceCounter), so a display locked to
// 60 Hz hands over 0.016666667 or 0.016666666 s, never 1/60 exactly. With a
// strict `>=` the accumulator sat a hair under a step: one frame in three ran
// no step and one in three ran two, so the player juddered on a smooth
// display. A step is now due within a microsecond (mtb::gameplay::reached),
// and the game never falls more than a microsecond behind the clock.
//
// Each game is run twice: once from tick-rounded frame times at several
// display rates, and once as a twin given exactly the steps those times are
// worth. The two must match after every frame.
#include "../Source/Core/stage_play.hpp"
#include "../Source/Core/survival_play.hpp"
#include "../Source/Core/stage_physics_bridge.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

#define CHECK(n,cond) do{if(!(cond)){std::printf("fixed-step pacing check %d failed (%s)\n",n,#cond);return n;}}while(0)

static const double step_dt=1.0/60.0;

// Time at the end of frame f on a display at `hz`, rounded to the clock's tick.
static std::int64_t frame_end(int f,double hz,std::int64_t tick_ns){
    const double ns=f*1e9/hz;
    return std::int64_t(std::llround(ns/double(tick_ns)))*tick_ns;
}
// Whole 60 Hz steps owed after `ns` of real time (half a microsecond of slack,
// inside the microsecond the games allow; no frame here lands in between).
static long steps_owed(std::int64_t ns){
    return long((ns+500)*60/1000000000LL);
}

struct Rate {double hz;std::int64_t tick_ns;};
static const Rate rates[]={
    {60,1},{60,100},{120,1},{120,100},{30,1},{30,100},
    {144,1},{75,1},{59.94,1},{59.94,100},{240,100},{50,100},
};

// Running right, then left, then right again, so the player keeps moving.
static double stage_move(int f){return (f/90)%2?-1.0:1.0;}
static bool same(const mtb::stage::StagePlay& a,const mtb::stage::StagePlay& b){
    return a.player().x==b.player().x&&a.player().y==b.player().y&&
           a.player().vx==b.player().vx&&a.player().vy==b.player().vy&&a.facing()==b.facing();
}
static mtb::survival::SurvivalInput survival_move(int f){
    mtb::survival::SurvivalInput in;
    switch((f/45)%4){case 0:in.move_x=1;break;case 1:in.move_y=1;break;case 2:in.move_x=-1;break;default:in.move_y=-1;}
    return in;
}
static bool same(const mtb::survival::SurvivalPlay& a,const mtb::survival::SurvivalPlay& b){
    return a.player().x==b.player().x&&a.player().y==b.player().y&&
           a.stalker().x==b.stalker().x&&a.stalker().y==b.stalker().y;
}

int main(){
    using mtb::stage::StagePlay;
    using mtb::survival::SurvivalPlay;

    // 1-2. The old judder, shown on the arithmetic alone: tick-rounded 60 Hz
    // frame times with a strict >= give zero- and two-step frames; with the
    // microsecond allowance every frame is one step.
    {
        double strict=0,allowed=0;int strict_bad=0,allowed_bad=0;std::int64_t prev=0;
        for(int f=1;f<=600;++f){
            const std::int64_t now=frame_end(f,60,1);const double s=(now-prev)/1e9;prev=now;
            strict+=s;allowed+=s;int a=0,b=0;
            while(strict>=step_dt){strict-=step_dt;++a;}
            while(mtb::gameplay::reached(allowed,step_dt)){allowed-=step_dt;++b;}
            strict_bad+=a!=1;allowed_bad+=b!=1;
        }
        CHECK(1,strict_bad>100);
        CHECK(2,allowed_bad==0);
    }

    // 3-6. StagePlay at each rate: every frame matches a twin stepped exactly
    // the owed number of times, and it is never more than a step behind.
    for(const auto& rate:rates){
        StagePlay game,twin;
        CHECK(3,game.reset()&&twin.reset());
        std::int64_t prev=0;long twin_steps=0;
        const int frames=int(rate.hz*6);
        for(int f=1;f<=frames;++f){
            const std::int64_t now=frame_end(f,rate.hz,rate.tick_ns);
            mtb::stage::PlayInput in;in.move=stage_move(f);
            CHECK(4,game.update((now-prev)/1e9,in));prev=now;
            const long owed=steps_owed(now);
            while(twin_steps<owed){CHECK(5,twin.update(step_dt,in));++twin_steps;}
            if(!same(game,twin)){
                std::printf("StagePlay at %g Hz (tick %lld ns) frame %d: x %.17g vs twin %.17g\n",
                            rate.hz,(long long)rate.tick_ns,f,game.player().x,twin.player().x);
                CHECK(6,false);
            }
        }
    }

    // 7-9. SurvivalPlay the same way.
    for(const auto& rate:rates){
        SurvivalPlay game,twin;
        CHECK(7,game.reset()&&twin.reset());
        std::int64_t prev=0;long twin_steps=0;
        const int frames=int(rate.hz*6);
        for(int f=1;f<=frames;++f){
            const std::int64_t now=frame_end(f,rate.hz,rate.tick_ns);
            const auto in=survival_move(f);
            CHECK(8,game.update((now-prev)/1e9,in));prev=now;
            const long owed=steps_owed(now);
            while(twin_steps<owed){if(!twin.step(step_dt,in))CHECK(8,false);++twin_steps;}
            if(!same(game,twin)){
                std::printf("SurvivalPlay at %g Hz (tick %lld ns) frame %d: x %.17g vs twin %.17g\n",
                            rate.hz,(long long)rate.tick_ns,f,game.player().x,twin.player().x);
                CHECK(9,false);
            }
        }
    }

    // 10-14. The physics bridge steps its provider on the same rule and says it
    // is caught up when what is left is under a step.
    {
        long provider_steps=0;
        mtb::stage::PhysicsCallbacks cb;
        cb.ready=[]{return true;};
        cb.add_body=[](const mtb::stage::PhysicsBodyState&){return true;};
        cb.set_velocity=[](std::uint64_t,double,double){return true;};
        cb.remove_body=[](std::uint64_t){return true;};
        cb.step=[&](double dt){provider_steps+=dt==step_dt;return true;};
        cb.read_body=[](std::uint64_t,mtb::stage::PhysicsBodyState&){return true;};
        cb.clear=[]{};
        for(const auto& rate:rates){
            mtb::stage::PhysicsBridge bridge;
            CHECK(10,bridge.select(mtb::stage::PhysicsProvider::MTBX,cb));
            provider_steps=0;std::int64_t prev=0;
            for(int f=1;f<=int(rate.hz*6);++f){
                const std::int64_t now=frame_end(f,rate.hz,rate.tick_ns);
                CHECK(11,bridge.advance((now-prev)/1e9));prev=now;
                if(provider_steps!=steps_owed(now)){
                    std::printf("bridge at %g Hz frame %d: %ld steps, owed %ld\n",rate.hz,f,provider_steps,steps_owed(now));
                    CHECK(12,false);
                }
            }
        }
        // A step a hair short of 1/60 (one clock tick under) still steps once
        // and is caught up; half a step does not step yet.
        mtb::stage::PhysicsBridge bridge;
        CHECK(13,bridge.select(mtb::stage::PhysicsProvider::MTBX,cb));
        provider_steps=0;
        CHECK(13,bridge.advance(0.016666666)&&provider_steps==1);
        CHECK(14,bridge.advance(step_dt/2)&&provider_steps==1);
        CHECK(14,bridge.advance(step_dt/2)&&provider_steps==2);
        // Bad times are still refused and step nothing.
        CHECK(14,!bridge.advance(std::numeric_limits<double>::quiet_NaN())&&!bridge.advance(-1)&&!bridge.advance(1)&&provider_steps==2);
    }

    // 15-16. A frame clearly short of a step (1 ms under) still waits, so the
    // allowance does not run the game fast: 60 frames of 1/60 - 1 ms make
    // 56 steps, not 60.
    {
        StagePlay game,twin;
        CHECK(15,game.reset()&&twin.reset());
        mtb::stage::PlayInput in;in.move=1;
        for(int f=0;f<60;++f)CHECK(15,game.update(step_dt-0.001,in));
        const long owed=long(std::floor(60*(step_dt-0.001)/step_dt+1e-9));
        for(long i=0;i<owed;++i)CHECK(16,twin.update(step_dt,in));
        CHECK(16,owed==56&&same(game,twin));
    }

    // 17. Bad frame times are still refused.
    {
        StagePlay game;SurvivalPlay survival;
        CHECK(17,game.reset()&&survival.reset());
        CHECK(17,!game.update(std::numeric_limits<double>::quiet_NaN(),{})&&!game.update(-1,{}));
    }

    std::printf("fixed_step_frame_pacing_test passed\n");
    return 0;
}
