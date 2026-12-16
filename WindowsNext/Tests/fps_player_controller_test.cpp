#include "../Source/Core/fps_player_controller.hpp"

#include <cmath>
#include <cstdlib>
#include <limits>
#include <iostream>

using namespace mtb::fps;
static bool near(double a, double b) { return std::abs(a-b) < 1e-9; }
static void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
int main() {
    ControllerState s;
    ControllerTuning t;
    ControllerInput i;
    MotionIntent m;
    i.move_forward = 0.5;
    require(update_controller(s,t,i,0.01,m), "forward input");
    require(near(m.horizontal_velocity.z,2.0), "analog magnitude preserved");
    i.move_forward = i.move_right = 1.0;
    require(update_controller(s,t,i,0.01,m), "diagonal input");
    require(near(std::hypot(m.horizontal_velocity.x,m.horizontal_velocity.z),4.0),
            "diagonal speed bounded");
    i.sprint = true;
    require(update_controller(s,t,i,0.01,m), "sprint");
    require(near(std::hypot(m.horizontal_velocity.x,m.horizontal_velocity.z),6.0),
            "sprint magnitude");
    s.yaw_degrees = 90;
    i = {}; i.move_forward = 1;
    require(update_controller(s,t,i,0.01,m), "rotated movement");
    require(near(m.horizontal_velocity.x,4.0) && near(m.horizontal_velocity.z,0),
            "camera-relative direction");
    i = {}; i.jump = true;
    require(update_controller(s,t,i,0.01,m) && m.jump_pressed, "rising jump");
    require(update_controller(s,t,i,0.01,m) && !m.jump_pressed, "held jump");
    i.jump = false;
    require(update_controller(s,t,i,0.01,m) && !m.jump_pressed, "release jump");
    i.jump = true;
    require(update_controller(s,t,i,0.01,m) && m.jump_pressed, "next jump");
    s = {}; i = {}; i.stick_look_right = 1;
    require(update_controller(s,t,i,0.2,m) && near(s.yaw_degrees,36), "stick rate");
    i = {}; i.mouse_right = 50;
    require(update_controller(s,t,i,0.01,m) && near(s.yaw_degrees,42), "mouse delta");
    i.mouse_up = 1000;
    require(update_controller(s,t,i,0.01,m) && near(s.pitch_degrees,85), "pitch clamp");
    i.mouse_up = -2000;
    require(update_controller(s,t,i,0.01,m) && near(s.pitch_degrees,-85), "negative clamp");
    s.yaw_degrees = 179; i = {}; i.mouse_right = 50;
    require(update_controller(s,t,i,0.02,m) && near(s.yaw_degrees,-175), "yaw wrap");
    s = {}; CameraIntent c;
    require(camera_intent(s,t,{2,3,4},c), "first-person camera");
    require(near(c.position.y,4.65) && near(c.position.z,4) &&
            near(c.forward.z,1), "first-person pose");
    s.view = ViewMode::ThirdPerson;
    require(camera_intent(s,t,{2,3,4},c), "third-person camera");
    require(near(c.position.z,1) && near(c.position.y,4.65), "third-person offset");
    s.pitch_degrees = 45;
    require(camera_intent(s,t,{2,3,4},c) &&
            near(std::hypot(c.forward.x,c.forward.y,c.forward.z),1), "unit forward");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    i = {}; i.mouse_right = nan; m.jump_pressed = true;
    m.horizontal_velocity.x = 123;
    const double yaw = s.yaw_degrees;
    require(!update_controller(s,t,i,0.01,m) && s.yaw_degrees == yaw &&
            m.jump_pressed && m.horizontal_velocity.x == 123, "atomic rejected input");
    i = {}; require(!update_controller(s,t,i,0,m), "zero timestep");
    require(!update_controller(s,t,i,0.3,m), "large timestep");
    i.mouse_up = 100001;
    require(!update_controller(s,t,i,0.01,m), "invalid mouse delta");
    i = {}; t.sprint_speed = 1;
    require(!update_controller(s,t,i,0.01,m), "invalid tuning");
    t = {}; c.position.x = 123;
    require(!camera_intent(s,t,{nan,0,0},c) && c.position.x == 123, "atomic camera error");
    s.view = static_cast<ViewMode>(255);
    require(!update_controller(s,t,i,0.01,m) && !camera_intent(s,t,{},c), "invalid view");

    // Sweep movement directions and camera yaw: bounded speed even at diagonals.
    s = {}; i = {};
    for (int angle = -180; angle <= 180; angle += 5) {
        s.yaw_degrees = angle;
        for (int x = -10; x <= 10; ++x) for (int z = -10; z <= 10; ++z) {
            i.move_right = static_cast<double>(x)/10;
            i.move_forward = static_cast<double>(z)/10;
            require(update_controller(s,t,i,0.01,m), "sweep update");
            const double expected = t.walk_speed *
                (std::min)(1.0,std::hypot(i.move_right,i.move_forward));
            require(near(std::hypot(m.horizontal_velocity.x,m.horizontal_velocity.z),expected),
                    "sweep movement magnitude");
        }
    }
    return 0;
}
