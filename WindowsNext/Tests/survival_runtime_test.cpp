#include "../Source/Core/survival_runtime.hpp"
#include <cmath>
#include <limits>
int main() {
    using namespace mtb::survival;
    SurvivalRuntime runtime;
    if (!runtime.controls().select(ControlStyle::Modern)) return 1;
    if (!runtime.camera().select(CameraMode::Follow)) return 2;
    std::vector<mtb::scene2d::Bounds> walls{{1,-10,0.1,20}};
    auto& player=runtime.player();
    player.x=0; player.y=0;
    if (!runtime.advance({1,0,0,0,false,false,false,false},.25,.5,.5,walls)) return 3;
    if (std::abs(player.x-.5)>1e-8) return 4;
    if (!runtime.advance({0,1,0,0,false,false,false,false},.25,.5,.5,walls)) return 5;
    if (player.y<=0) return 6;
    if (!runtime.camera().set_fov(90) || runtime.camera().fov_degrees()!=90) return 7;
    if (runtime.camera().select(CameraMode::FreeDebug)) return 8;
    runtime.camera().set_developer_access(true);
    if (!runtime.camera().select(CameraMode::FreeDebug) || !runtime.camera().set_time_scale(2)) return 9;
    if (!runtime.advance({},.25,.5,.5,walls)) return 10;

    // The camera time-scale setting must affect simulation time.
    SurvivalRuntime normal_time,fast_time;
    if (!normal_time.controls().select(ControlStyle::Modern) ||
        !fast_time.controls().select(ControlStyle::Modern)) return 11;
    fast_time.camera().set_developer_access(true);
    if (!fast_time.camera().set_time_scale(2.0)) return 12;
    if (!normal_time.advance({1,0,0,0,false,false,false,false},.1,.5,.5,{}) ||
        !fast_time.advance({1,0,0,0,false,false,false,false},.1,.5,.5,{})) return 13;
    // Twice as fast covers exactly twice the ground.
    const double normal_moved=normal_time.player().x,fast_moved=fast_time.player().x;
    if (!(normal_moved>0) || std::fabs(fast_moved-2*normal_moved)>1e-9) return 14;

    const auto before_invalid=fast_time.player();
    if (fast_time.advance({},.3,.5,.5,{})) return 15; // longer than one allowed step
    if (fast_time.advance({},std::numeric_limits<double>::quiet_NaN(),.5,.5,{})) return 16;
    if (fast_time.player().x!=before_invalid.x ||
        fast_time.player().y!=before_invalid.y ||
        fast_time.player().heading!=before_invalid.heading) return 17;
    return 0;
}
