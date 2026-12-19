#include "../Source/Core/fps_movement_provider.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace mtb::fps;
static void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
static bool near(double a, double b) { return std::abs(a-b) < 1e-9; }
static bool same(Vec3 a, Vec3 b) { return a.x==b.x && a.y==b.y && a.z==b.z; }
static bool same(const PlayerState& a, const PlayerState& b) {
    return a.controller.yaw_degrees==b.controller.yaw_degrees &&
           a.controller.pitch_degrees==b.controller.pitch_degrees &&
           a.controller.view==b.controller.view &&
           a.controller.previous_jump==b.controller.previous_jump &&
           same(a.body.foot_position,b.body.foot_position) &&
           same(a.body.velocity,b.body.velocity) && a.body.grounded==b.body.grounded;
}
static bool same(const PlayerFrame& a, const PlayerFrame& b) {
    return same(a.requested_motion.horizontal_velocity,b.requested_motion.horizontal_velocity) &&
           a.requested_motion.jump_pressed==b.requested_motion.jump_pressed &&
           same(a.ideal_camera.position,b.ideal_camera.position) &&
           same(a.ideal_camera.forward,b.ideal_camera.forward) &&
           a.ideal_camera.fov_degrees==b.ideal_camera.fov_degrees;
}

int main() {
    PlayerState player;
    player.body.grounded = true;
    ControllerTuning tuning;
    CharacterShape shape;
    ControllerInput input;
    PlayerFrame frame;
    unsigned calls = 0;
    unsigned jumps = 0;
    // Test double only: a flat floor and a wall at z=1. Not a real MTBX solver.
    MovementProvider mock = [&](const MovementQuery& q) -> std::optional<BodyState> {
        ++calls;
        require(q.shape.radius == shape.radius && q.shape.height == shape.height &&
                q.seconds > 0 && q.seconds <= 0.25, "query contract");
        BodyState next = q.previous;
        next.velocity.x = q.intent.horizontal_velocity.x;
        next.velocity.z = q.intent.horizontal_velocity.z;
        if (q.intent.jump_pressed && next.grounded) {
            ++jumps;
            next.velocity.y = 3.0;
            next.grounded = false;
        }
        if (!next.grounded) next.velocity.y -= 9.81 * q.seconds;
        next.foot_position.x += next.velocity.x * q.seconds;
        next.foot_position.z += next.velocity.z * q.seconds;
        next.foot_position.y += next.velocity.y * q.seconds;
        if (next.foot_position.z > 1.0) {
            next.foot_position.z = 1.0; next.velocity.z = 0.0;
        }
        if (next.foot_position.y <= 0) {
            next.foot_position.y = 0; next.velocity.y = 0; next.grounded = true;
        }
        return next;
    };

    input.move_forward = 1;
    require(advance_player(player,tuning,shape,input,0.25,mock,frame), "move");
    require(near(player.body.foot_position.z,1) &&
            near(frame.ideal_camera.position.z,1), "camera from resolved body");
    require(advance_player(player,tuning,shape,input,0.25,mock,frame), "wall");
    require(near(player.body.foot_position.z,1) && near(player.body.velocity.z,0) &&
            near(frame.requested_motion.horizontal_velocity.z,4), "provider owns contacts");

    input = {}; input.jump = true;
    require(advance_player(player,tuning,shape,input,0.01,mock,frame) &&
            frame.requested_motion.jump_pressed && jumps==1 &&
            !player.body.grounded, "grounded jump request");
    require(advance_player(player,tuning,shape,input,0.01,mock,frame) &&
            !frame.requested_motion.jump_pressed && jumps==1, "held jump");
    input.jump=false;
    require(advance_player(player,tuning,shape,input,0.01,mock,frame), "release jump");
    input.jump=true;
    require(advance_player(player,tuning,shape,input,0.01,mock,frame) &&
            frame.requested_motion.jump_pressed && jumps==1, "provider rejects airborne jump");
    input = {};
    for (int n=0;n<100;++n)
        require(advance_player(player,tuning,shape,input,0.01,mock,frame), "fall updates");
    require(player.body.grounded && near(player.body.foot_position.y,0) &&
            near(frame.ideal_camera.position.y,tuning.eye_height), "land and camera");

    player.controller.view = ViewMode::ThirdPerson;
    require(advance_player(player,tuning,shape,input,0.01,mock,frame) &&
            near(frame.ideal_camera.position.z,player.body.foot_position.z-3), "ideal third person");

    PlayerState original=player;
    PlayerFrame old_frame=frame;
    const auto unchanged = [&](){return same(player,original) && same(frame,old_frame);};
    input.mouse_right=200; input.jump=true;
    const MovementProvider rejected = [](const MovementQuery&) -> std::optional<BodyState> {
        return std::nullopt;
    };
    require(!advance_player(player,tuning,shape,input,0.01,rejected,frame) &&
            unchanged(), "provider failure atomic");
    const MovementProvider throwing = [](const MovementQuery&) -> std::optional<BodyState> {
        throw std::runtime_error("test failure");
    };
    require(!advance_player(player,tuning,shape,input,0.01,throwing,frame) &&
            unchanged(), "provider exception atomic");
    const MovementProvider bad = [](const MovementQuery& q) -> std::optional<BodyState> {
        BodyState result=q.previous;
        result.velocity.x=std::numeric_limits<double>::infinity();
        return result;
    };
    require(!advance_player(player,tuning,shape,input,0.01,bad,frame) &&
            unchanged(), "invalid provider result atomic");
    require(!advance_player(player,tuning,shape,input,0.01,{},frame) &&
            unchanged(), "no provider fails closed");
    const auto before=calls;
    require(!advance_player(player,tuning,shape,input,1,mock,frame) &&
            unchanged() && calls==before, "bad time not sent to provider");
    CharacterShape invalid; invalid.height=0.5;
    require(!advance_player(player,tuning,invalid,input,0.01,mock,frame) &&
            unchanged() && calls==before, "bad shape rejected");
    ControllerTuning invalid_tuning; invalid_tuning.eye_height=2.0;
    require(!advance_player(player,invalid_tuning,shape,input,0.01,mock,frame) &&
            unchanged() && calls==before, "invalid eye height rejected");
    require(advance_player(player,tuning,shape,input,0.01,mock,frame) &&
            frame.requested_motion.jump_pressed && jumps==2, "retry retains jump edge");
    return 0;
}
