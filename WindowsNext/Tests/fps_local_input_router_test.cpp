#include "../Source/Core/fps_local_input_router.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::fps;

static void require(bool value,const char* message) {
    if(!value){std::cerr<<message<<'\n';std::exit(1);}
}

static bool neutral(const ControllerInput& i) {
    return i.move_right==0.0&&i.move_forward==0.0&&i.stick_look_right==0.0&&
           i.stick_look_up==0.0&&i.mouse_right==0.0&&i.mouse_up==0.0&&!i.sprint&&!i.jump;
}

int main() {
    SplitScreenRoster roster;
    LocalInputRouter router;
    std::array<LocalInputBinding,maximum_local_players> bindings{};
    std::array<LocalInputSample,maximum_local_players> samples{};
    LocalInputFrame frame{};
    require(!router.configure(roster,1,bindings,0)&&
            !router.route(roster,1,samples,0,frame),"unconfigured");
    require(roster.configure({100,4,8,true})&&roster.join(2,100,3)&&
            roster.join(1,100,0)&&roster.join(3,200,0),"mixed roster");
    require(roster.connected_local_at(0)->player_id==1&&
            !roster.connected_local_at(2)&&!roster.connected_local_at(4),"local query");
    bindings[0]={2,22,3,{}};
    bindings[1]={1,11,0,{}};
    auto& remap=bindings[1].mapping;
    remap.axes[0]={4,true,0.2};
    remap.sprint_button=31;remap.jump_button=6;
    remap.mouse_enabled=true;remap.invert_mouse_y=true;
    require(router.configure(roster,1,bindings,2),"configure");
    auto bad=bindings;
    bad[0].device_id=11;
    require(!router.configure(roster,2,bad,2)&&router.revision()==1,"duplicate device");
    bad=bindings;bad[0].player_id=3;
    require(!router.configure(roster,2,bad,2),"remote player");
    bad=bindings;bad[0].seat=99;
    require(!router.configure(roster,2,bad,2),"bad seat");
    bad=bindings;bad[0].mapping.axes[1].axis=0;
    require(!router.configure(roster,2,bad,2),"duplicate axis");
    bad=bindings;bad[0].mapping.axes[0].dead_zone=1.0;
    require(!router.configure(roster,2,bad,2),"dead zone");
    bad=bindings;bad[0].mapping.jump_button=32;
    require(!router.configure(roster,2,bad,2),"button bounds");
    require(!router.configure(roster,1,bindings,2)&&
            !router.configure(roster,2,bindings,5),"revision and bounds");

    samples[0].device_id=22;samples[0].binding_revision=1;samples[0].frame=1;
    samples[0].axes[1]=-1.0;samples[0].buttons=2U;
    samples[0].mouse_right=50.0;
    samples[1].device_id=11;samples[1].binding_revision=1;samples[1].frame=1;
    samples[1].axes[4]=0.6;samples[1].axes[2]=0.25;
    samples[1].buttons=(std::uint32_t{1}<<31U)|(std::uint32_t{1}<<6U);
    samples[1].mouse_right=3.0;samples[1].mouse_up=7.0;
    require(router.route(roster,1,samples,2,frame)&&frame.count==2&&
            frame.players[0].player_id==1&&frame.players[1].player_id==2&&
            frame.players[0].status==LocalInputStatus::Ready&&
            frame.players[1].status==LocalInputStatus::Ready,"seat order and isolation");
    const auto a=frame.players[0].input,b=frame.players[1].input;
    require(std::abs(a.move_right+0.5)<1e-12&&a.stick_look_right==0.25&&
            a.sprint&&a.jump&&a.mouse_right==3.0&&a.mouse_up==-7.0,"remap");
    require(b.move_forward==-1.0&&!b.sprint&&b.jump&&b.mouse_right==0.0,"other device");
    ControllerState first{},second{};
    MotionIntent first_motion{},second_motion{};
    require(update_controller(first,{},a,0.01,first_motion)&&
            update_controller(second,{},b,0.01,second_motion)&&
            first.yaw_degrees!=second.yaw_degrees&&first_motion.jump_pressed&&
            second_motion.jump_pressed,"independent real controller integration");
    require(!router.route(roster,1,samples,2,frame)&&frame.count==0,"replay clears output");
    samples[0].frame=2;samples[1].frame=2;
    auto duplicate=samples;duplicate[1]=duplicate[0];
    require(!router.route(roster,2,duplicate,2,frame)&&frame.count==0,"duplicate sample");
    auto invalid=samples;invalid[0].axes[7]=std::numeric_limits<double>::quiet_NaN();
    require(!router.route(roster,2,invalid,2,frame),"NaN raw input");
    invalid=samples;invalid[0].axes[0]=1.01;
    require(!router.route(roster,2,invalid,2,frame),"axis range");
    invalid=samples;invalid[0].mouse_up=100001.0;
    require(!router.route(roster,2,invalid,2,frame),"mouse bounds");
    invalid=samples;invalid[0].device_id=999;
    require(!router.route(roster,2,invalid,2,frame),"unbound device");
    invalid=samples;invalid[0].frame=3;
    require(!router.route(roster,2,invalid,2,frame),"future sample");
    require(router.route(roster,2,samples,1,frame)&&
            frame.players[0].status==LocalInputStatus::Missing&&neutral(frame.players[0].input)&&
            frame.players[1].status==LocalInputStatus::Ready,"missing never caches stale input");

    const auto old_revision=roster.local_revision();
    require(roster.disconnect(3)&&roster.local_revision()==old_revision,"remote lifecycle unaffected");
    require(router.route(roster,3,samples,0,frame)&&frame.count==2&&
            neutral(frame.players[1].input),"zero samples, remote change");
    require(roster.disconnect(1)&&!roster.connected_local_at(0)&&
            !router.route(roster,4,samples,0,frame),"local disconnect requires reconfiguration");
    require(router.configure(roster,2,bindings,1),"remaining local mapping");
    samples[0].frame=1;
    require(!router.route(roster,1,samples,1,frame),"obsolete revision");
    samples[0].binding_revision=2;
    require(router.route(roster,1,samples,1,frame)&&frame.count==1&&
            frame.players[0].player_id==2,"disconnected local absent");
    require(roster.reconnect(1,100,0)&&!router.route(roster,2,samples,0,frame),
            "reconnect invalidates old mapping");
    require(router.configure(roster,3,bindings,1)&&router.route(roster,1,samples,0,frame)&&
            frame.count==2&&frame.players[0].status==LocalInputStatus::Unbound&&
            neutral(frame.players[0].input),"unbound returning player");
    require(roster.leave(1)&&roster.join(9,100,0)&&
            !router.route(roster,2,samples,0,frame),"replacement identity");
    require(roster.configure({100,4,8,true})&&!router.route(roster,2,samples,0,frame),
            "new session invalidates previous configuration");
    require(roster.join(2,100,3)&&roster.join(1,100,0)&&roster.join(4,100,2)&&
            roster.join(5,100,1),"four local");
    bindings[2]={4,44,2,{}};bindings[3]={5,55,1,{}};
    require(router.configure(roster,4,bindings,4),"four device bindings");
    for(std::size_t i=0;i<samples.size();++i) {
        samples[i]={};samples[i].device_id=bindings[i].device_id;
        samples[i].binding_revision=4;samples[i].axes[1]=static_cast<double>(i+1U)/4.0;
    }
    constexpr std::uint64_t frames=10000U;
    for(std::uint64_t tick=1;tick<=frames;++tick) {
        for(auto& sample:samples)sample.frame=tick;
        require(router.route(roster,tick,samples,4,frame)&&frame.count==4,"four player frame");
        require(frame.players[0].player_id==1&&frame.players[0].input.move_forward==0.5&&
                frame.players[1].player_id==5&&frame.players[1].input.move_forward==1.0&&
                frame.players[2].player_id==4&&frame.players[2].input.move_forward==0.75&&
                frame.players[3].player_id==2&&frame.players[3].input.move_forward==0.25,
                "four player isolation sweep");
    }
    require(router.configure(roster,5,bindings,0)&&router.route(roster,1,samples,0,frame)&&
            frame.count==4&&frame.players[0].status==LocalInputStatus::Unbound,
            "explicit clear");
    return 0;
}
