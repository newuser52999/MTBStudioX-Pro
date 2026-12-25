// PhysicsBridge::advance after the provider refuses a world step.
// Before the fix the bridge kept the time it had not stepped: the next frame
// ran the whole backlog at once (15 steps for a normal 1/60 s frame, a
// quarter-second jump) and still failed, and with 0.25 s frames every later
// call failed for good. Survival keeps one bridge across level restarts, so
// the stale time also moved the player twice on the first frame after one.
#include "../Source/Core/stage_physics_bridge.hpp"
#include "../Source/Core/stage_physics_basic.hpp"
#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace mtb::stage;

namespace {
int failures=0;
void check(bool ok,const char* what){
    if(!ok){++failures;std::fprintf(stderr,"stage_physics_step_failure_test: %s\n",what);}
}

// A provider that counts steps and can refuse or throw on a chosen step.
struct Provider {
    unsigned steps=0;
    unsigned fail_at=0;     // 1-based step number to refuse; 0 = never
    bool throw_instead=false;
    unsigned attempts=0;
    PhysicsCallbacks callbacks(){
        PhysicsCallbacks c;
        c.ready=[]{return true;};
        c.add_body=[](const PhysicsBodyState&){return true;};
        c.set_velocity=[](std::uint64_t,double,double){return true;};
        c.set_position=[](std::uint64_t,double,double){return true;};
        c.remove_body=[](std::uint64_t){return true;};
        c.step=[this](double){
            ++attempts;
            if(fail_at&&attempts==fail_at){
                fail_at=0;
                if(throw_instead)throw std::runtime_error("provider failed");
                return false;
            }
            ++steps;return true;
        };
        c.read_body=[](std::uint64_t,PhysicsBodyState&){return true;};
        c.clear=[]{};
        return c;
    }
};

struct Rig {
    Provider provider;
    PhysicsBridge bridge;
    Rig(){check(bridge.select(PhysicsProvider::MTBX,provider.callbacks()),"select provider");}
    unsigned run(double dt,bool& ok){provider.steps=0;ok=bridge.advance(dt);return provider.steps;}
};
}

int main(){
    const double frame=1.0/60.0;

    // Normal frames are unchanged.
    {
        Rig r;bool ok=true;unsigned total=0;
        for(int i=0;i<600;++i){total+=r.run(frame,ok);check(ok,"60 Hz frame failed");}
        check(total==600,"600 frames at 60 Hz should give 600 steps");
        total=0;for(int i=0;i<1200;++i){total+=r.run(frame/2,ok);check(ok,"120 Hz frame failed");}
        check(total==600,"1200 frames at 120 Hz should give 600 steps");
        for(int i=0;i<100;++i){check(r.run(.25,ok)==15&&ok,"a 0.25 s frame should run 15 steps and succeed");}
        check(r.run(1.0/30.0,ok)==2&&ok,"a 30 Hz frame should run 2 steps");
    }

    // A refused step on a slow frame, then more slow frames.
    {
        Rig r;bool ok=true;
        r.provider.fail_at=4;
        r.run(.25,ok);check(!ok,"the refused frame reports failure");
        for(int i=0;i<4;++i){
            const unsigned steps=r.run(.25,ok);
            check(ok,"slow frames after a refused step must succeed again");
            check(steps==15,"slow frames after a refused step run 15 steps");
        }
    }

    // A refused step, then a normal frame: one step, not the backlog.
    {
        Rig r;bool ok=true;
        r.provider.fail_at=1;r.run(.25,ok);check(!ok,"refused frame");
        check(r.run(frame,ok)==1&&ok,"next 60 Hz frame runs exactly one step");
        check(r.run(frame,ok)==1&&ok,"and the one after it too");
    }

    // Failure part way through a frame (third of six steps).
    {
        Rig r;bool ok=true;
        r.provider.fail_at=3;
        check(r.run(.1,ok)==2&&!ok,"two steps then a refusal");
        check(r.run(frame,ok)==1&&ok,"after a mid-frame refusal one step follows");
    }

    // A throwing provider is treated the same way.
    {
        Rig r;bool ok=true;
        r.provider.fail_at=2;r.provider.throw_instead=true;
        r.run(.25,ok);check(!ok,"a throwing step reports failure");
        check(r.run(frame,ok)==1&&ok,"after a throwing step one step follows");
        for(int i=0;i<3;++i)check(r.run(.25,ok)==15&&ok,"slow frames after a throw succeed");
    }

    // Refused input times do not touch the queued time.
    {
        Rig r;bool ok=true;
        check(r.run(frame/2,ok)==0&&ok,"half a step queues");
        check(r.run(std::nan(""),ok)==0&&!ok,"NaN refused");
        check(r.run(-1,ok)==0&&!ok,"negative refused");
        check(r.run(.3,ok)==0&&!ok,"over 0.25 s refused");
        check(r.run(frame/2,ok)==1&&ok,"the queued half step is still there");
    }

    // With the built-in provider a body moves one step's worth, not a burst.
    {
        BasicPhysics basic;
        auto callbacks=basic.callbacks();
        bool refuse=false;
        auto real_step=callbacks.step;
        callbacks.step=[&](double dt){if(refuse){refuse=false;return false;}return real_step(dt);};
        PhysicsBridge bridge;
        check(bridge.select(PhysicsProvider::External,callbacks),"select basic provider");
        check(bridge.register_character({7,0,0,60,0}),"register a body moving 60 units/s");
        refuse=true;check(!bridge.advance(.25),"refused world step");
        PhysicsBodyState before{},after{};
        check(bridge.read_character(7,before),"read before");
        check(bridge.advance(frame),"next frame succeeds");
        check(bridge.read_character(7,after),"read after");
        check(std::abs((after.x-before.x)-1.0)<1e-9,"body moves 1 unit (one step at 60 units/s), not 15");
    }

    if(failures){std::fprintf(stderr,"stage_physics_step_failure_test: %d checks failed\n",failures);return 1;}
    std::puts("stage_physics_step_failure_test passed");
    return 0;
}
