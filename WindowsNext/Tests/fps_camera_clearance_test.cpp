#include "../Source/Core/fps_camera_clearance.hpp"
#include "../Source/Core/fps_playstyle_profiles.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace mtb::fps;
static void require(bool ok,const char* message) {
    if (!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
static bool near(double a,double b) { return std::abs(a-b)<1e-9; }
int main() {
    ControllerState controller;
    ControllerTuning tuning;
    CameraClearanceTuning clearance;
    CameraIntent camera;
    unsigned calls=0;
    const CameraSweepProvider half=[&](const CameraSweep& q)->std::optional<CameraSweepResult>{
        ++calls;
        require(near(q.from.y,1.65)&&near(q.from.z,0)&&near(q.to.z,-3)&&
                near(q.radius,clearance.radius),"sphere sweep geometry");
        return CameraSweepResult{0.5,false};
    };
    require(resolve_camera_clearance(controller,tuning,clearance,{},half,camera) &&
            calls==0 && near(camera.position.z,0),"first-person skips sweep");
    controller.view=ViewMode::ThirdPerson;
    require(resolve_camera_clearance(controller,tuning,clearance,{},half,camera) &&
            calls==1 && near(camera.position.z,-1.4),"clip to margin");
    require(near(camera.forward.z,1)&&near(camera.fov_degrees,tuning.fov_degrees),
            "orientation and FOV unchanged");
    const CameraSweepProvider full=[](const CameraSweep&)->std::optional<CameraSweepResult>{
        return CameraSweepResult{1.0,false};
    };
    require(resolve_camera_clearance(controller,tuning,clearance,{},full,camera)&&
            near(camera.position.z,-3),"clear sweep keeps full distance");
    const CameraSweepProvider close=[](const CameraSweep&)->std::optional<CameraSweepResult>{
        return CameraSweepResult{0.01,false};
    };
    require(resolve_camera_clearance(controller,tuning,clearance,{},close,camera)&&
            near(camera.position.z,0),"margin never moves beyond eye");
    camera.position.x=123;
    const auto unchanged=[&](){return camera.position.x==123;};
    require(!resolve_camera_clearance(controller,tuning,clearance,{}, {},camera)&&
            unchanged(),"no provider fails closed");
    for (const auto value : {-0.1,1.1,std::numeric_limits<double>::quiet_NaN()}) {
        const CameraSweepProvider invalid=[value](const CameraSweep&)->std::optional<CameraSweepResult>{
            return CameraSweepResult{value,false};
        };
        require(!resolve_camera_clearance(controller,tuning,clearance,{},invalid,camera)&&
                unchanged(),"invalid fraction atomic");
    }
    const CameraSweepProvider overlap=[](const CameraSweep&)->std::optional<CameraSweepResult>{
        return CameraSweepResult{0.0,true};
    };
    require(!resolve_camera_clearance(controller,tuning,clearance,{},overlap,camera)&&
            unchanged(),"initial overlap fails closed");
    const CameraSweepProvider missing=[](const CameraSweep&)->std::optional<CameraSweepResult>{
        return std::nullopt;
    };
    require(!resolve_camera_clearance(controller,tuning,clearance,{},missing,camera)&&
            unchanged(),"missing sweep result atomic");
    const CameraSweepProvider throwing=[](const CameraSweep&)->std::optional<CameraSweepResult>{
        throw std::runtime_error("query failed");
    };
    require(!resolve_camera_clearance(controller,tuning,clearance,{},throwing,camera)&&
            unchanged(),"sweep exception atomic");
    auto invalid_clearance=clearance; invalid_clearance.radius=0;
    require(!resolve_camera_clearance(controller,tuning,invalid_clearance,{},full,camera)&&
            unchanged(),"invalid radius atomic");
    tuning.third_person_distance=0;
    require(resolve_camera_clearance(controller,tuning,clearance,{}, {},camera)&&
            near(camera.position.z,0),"zero offset needs no sweep");
    tuning=ControllerTuning{};
    controller.yaw_degrees=90;
    controller.pitch_degrees=30;
    require(resolve_camera_clearance(controller,tuning,clearance,{1,2,3},full,camera)&&
            near(camera.position.y,2+1.65-1.5),"pitched rotated camera");

    // Sweep 101 obstruction fractions across several angles, check the exact
    // contracted distance and forward direction.
    for (int angle=-180;angle<=180;angle+=30) {
        controller.yaw_degrees=angle;
        for(int fraction_index=0;fraction_index<=100;++fraction_index) {
            const double fraction=static_cast<double>(fraction_index)/100.0;
            const CameraSweepProvider test=[fraction](const CameraSweep&)->std::optional<CameraSweepResult>{
                return CameraSweepResult{fraction,false};
            };
            require(resolve_camera_clearance(controller,tuning,clearance,{},test,camera),"sweep");
            const double distance=std::hypot(camera.position.x,
                camera.position.y-tuning.eye_height,camera.position.z);
            const double expected=fraction==1?3.0:(std::max)(0.0,3*fraction-0.1);
            require(near(distance,expected),"contracted distance");
        }
    }
    PlayerState state;
    state.controller.view=ViewMode::ThirdPerson;
    ControllerInput input;input.mouse_right=100;input.jump=true;
    PlayerFrame frame;frame.ideal_camera.position.x=456;
    const MovementProvider motion=[](const MovementQuery& q)->std::optional<BodyState>{
        BodyState b=q.previous;b.foot_position.z=5;return b;
    };
    require(!advance_player_with_camera(state,tuning,{},input,0.01,motion,clearance,missing,frame)&&
            near(state.body.foot_position.z,0)&&near(state.controller.yaw_degrees,0)&&
            !state.controller.previous_jump&&frame.ideal_camera.position.x==456,
            "combined camera failure atomic");
    require(advance_player_with_camera(state,tuning,{},input,0.01,motion,clearance,full,frame)&&
            near(state.body.foot_position.z,5)&&state.controller.previous_jump&&
            frame.requested_motion.jump_pressed,"successful retry commits");

    const auto retro=playstyle_profile(Playstyle::RetroArena);
    const auto sci=playstyle_profile(Playstyle::SciFiAction);
    const auto modern=playstyle_profile(Playstyle::ModernAction);
    require(retro&&sci&&modern&&retro->movement.valid()&&sci->movement.valid()&&
            modern->movement.valid(),"presets valid");
    require(retro->movement.walk_speed>sci->movement.walk_speed&&
            sci->movement.walk_speed>modern->movement.walk_speed,"distinct defaults");
    auto custom=retro->movement;custom.walk_speed=5;
    require(custom.valid()&&near(retro->movement.walk_speed,6),"editable independent copy");
    require(!playstyle_profile(static_cast<Playstyle>(255)),"invalid profile");
    return 0;
}
