#include "../Source/Core/survival_runtime.hpp"
#include <cmath>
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
    return 0;
}
