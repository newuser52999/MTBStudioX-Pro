#include "../Source/Core/platformer_controller.hpp"
#include <vector>\n#include <limits>\n#include <cmath>
int main() {
    using namespace mtb::platformer;
    Tuning tuning;
    Motion player; player.x=40; player.y=0;
    std::vector<mtb::scene2d::Bounds> solids{{-100,100,400,20},{50,0,10,80}};
    if (!advance_with_collision(player,tuning,{1,false,false},.1,10,20,solids)) return 1;
    if (player.x>40.000001) return 2;
    player.x=0; player.y=80; player.vy=10;
    if (!advance_with_collision(player,tuning,{0,false,false},.1,10,20,solids)) return 3;
    if (!player.grounded || player.y!=80 || player.vy!=0) return 4;
    if (!advance_with_collision(player,tuning,{0,true,false},.016,10,20,solids)) return 5;
    if (player.grounded || player.vy>=0) return 6;
    std::vector<mtb::scene2d::Bounds> invalid{{0,0,-1,2}};
    if (advance_with_collision(player,tuning,{},.016,10,20,invalid)) return 7;

    // Invalid dt and tuning must fail without changing the character.
    const Motion before_invalid=player;
    if (advance_with_collision(player,tuning,{},0.0,10,20,solids)) return 8;
    if (player.x!=before_invalid.x||player.y!=before_invalid.y||
        player.vx!=before_invalid.vx||player.vy!=before_invalid.vy||
        player.grounded!=before_invalid.grounded) return 9;
    Tuning bad_tuning=tuning;bad_tuning.acceleration=-1.0;
    if (advance_with_collision(player,bad_tuning,{1,true,false},.016,10,20,solids)) return 10;
    if (player.x!=before_invalid.x||player.y!=before_invalid.y||
        player.vx!=before_invalid.vx||player.vy!=before_invalid.vy) return 11;
    Motion bad_motion=player;bad_motion.vx=std::numeric_limits<double>::infinity();
    if (advance_with_collision(bad_motion,tuning,{},.016,10,20,solids)) return 12;
    if (!std::isinf(bad_motion.vx)) return 13;
    return 0;
}
