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
    Motion bash_player; bash_player.grounded=true; bash_player.has_double_jump=true; TargetMotion target;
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
    if(!melee_hit(combat,28.0,1.0,shards,hp,ori)||hp!=963.0) return 12;
    if(!spike(combat,165.0,shards,hp,ori)||hp!=741.0) return 13;
    if(!regenerate(combat,ori)) return 14;
    Motion invalid;
    if(ori::step(invalid,ori,base,{0.0,false,false},false,-1.0)) return 15;
    // Numeric overflow must reject without partially mutating the live state.
    Motion overflow; overflow.x=1.79e308; overflow.vx=1.0e308;
    const Motion before=overflow;
    mtb::platformer::Tuning no_accel=base; no_accel.acceleration=0;
    no_accel.gravity=0; no_accel.max_fall_speed=1.0e308;
    if(ori::step(overflow,ori,no_accel,{0.0,false,false},false,0.05)) return 16;
    if(overflow.x!=before.x||overflow.vx!=before.vx) return 17;
    int wall_normal=0;
    if(!wall_normal_from_resolution(false,true,wall_normal)||wall_normal!=-1) return 24;
    if(!wall_normal_from_resolution(true,false,wall_normal)||wall_normal!=1) return 25;
    if(wall_normal_from_resolution(true,true,wall_normal)||
       wall_normal_from_resolution(false,false,wall_normal)) return 26;
    Motion wall; wall.vy=30.0; wall.grounded=false;
    if(!wall_slide(wall,true,-1,ori)||wall.vy!=ori.wall_slide_speed) return 20;
    if(!wall_jump(wall,true,-1,ori)||wall.vx!=-ori.wall_jump_horizontal_speed||
       wall.vy!=-ori.wall_jump_vertical_speed) return 21;
    if(!wall_jump(wall,true,1,ori)||wall.vx!=ori.wall_jump_horizontal_speed) return 28;
    const Motion wall_before=wall;
    Motion rising_wall; rising_wall.vy=-12.0; rising_wall.grounded=false;
    if(!wall_slide(rising_wall,true,1,ori)||rising_wall.vy!=-12.0) return 27;
    if(wall_jump(wall,false,-1,ori)) return 22;
    if(wall.vx!=wall_before.vx||wall.vy!=wall_before.vy) return 23;
    Motion grapple_overflow; grapple_overflow.x=1.0e308;
    const Motion grapple_before=grapple_overflow;
    if(ori::grapple_reel(grapple_overflow,-1.0e308,0.0,1.0/120.0,ori)) return 18;
    if(grapple_overflow.x!=grapple_before.x||grapple_overflow.y!=grapple_before.y) return 19;
    Motion huge; TargetMotion huge_target;
    if(bash_release(huge,huge_target,1.7e308,1.7e308,ori)) return 29;
    Motion falling; falling.vy=base.max_fall_speed;
    if(!ori::step(falling,ori,base,{0.0,false,false},false,1.0/120.0)||
       falling.vy!=base.max_fall_speed) return 30;
    double defeated=0.0;
    const double energy_before=combat.energy;
    if(melee_hit(combat,28.0,1.0,shards,defeated,ori)||combat.energy!=energy_before) return 31;
    if(spike(combat,165.0,shards,defeated,ori)||combat.energy!=energy_before) return 32;
    auto bad_tuning=ori; bad_tuning.grapple_detach_pop=-1.0;
    if(grapple_detach(p,bad_tuning)) return 33;
    return 0;
}
