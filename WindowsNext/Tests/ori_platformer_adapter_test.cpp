#include "../Source/Core/ori_platformer_adapter.hpp"
#include <cmath>
int main() {
    using namespace mtb::platformer;
    using namespace mtb::platformer::ori;
    mtb::platformer::ori::Tuning ori; mtb::platformer::Tuning base; base.jump_speed=16.5; base.run_speed=11.5;
    Motion p; p.grounded=true; p.has_double_jump=true;
    if(!ori::step(p,ori,base,{0.0,true,false},false,1.0/120.0)) return 1;
    if(p.grounded||p.vy>=0||p.jump_buffer_left!=0) return 2;
    const double rising=p.vy;
    if(!ori::step(p,ori,base,{0.0,false,false},true,1.0/120.0)) return 3;
    if(!(p.vy>rising)) return 4; // jump cut reduces upward velocity magnitude
    Motion bash_player; bash_player.grounded=true; TargetMotion target;
    if(!bash_release(bash_player,target,0.0,1.0,ori)) return 5;
    if(bash_player.vy>=0||target.vy<=0||!bash_player.can_dash||
       !bash_player.double_jump_available) return 6;
    CombatState combat; combat.energy=4.0; double hp=1000.0; Shards shards;
    if(!launch(bash_player,combat,3.0,4.0,ori)) return 7;
    if(std::abs(std::hypot(bash_player.vx,bash_player.vy)-ori.launch_speed)>1e-9) return 8;
    if(!grapple_reel(bash_player,20.0,20.0,1.0/120.0,ori)) return 9;
    if(!grapple_detach(bash_player,ori)||bash_player.vy>=0) return 10;
    shards.damage_bonus=.35; shards.flying_target_bonus=.25;
    if(damage(100.0,1.0,shards,1.0,true)!=160.0) return 11;
    if(!melee_hit(combat,28.0,1.0,shards,hp,ori)||hp!=972.0) return 12;
    if(!spike(combat,165.0,shards,hp,ori)||hp!=749.0) return 13;
    if(!regenerate(combat,ori)) return 14;
    Motion invalid;
    if(ori::step(invalid,ori,base,{0.0,false,false},false,-1.0)) return 15;
    return 0;
}
