#pragma once
// MTBStudioX Pro — Ori-inspired adapter for the existing platformer Motion state.
// C++20, renderer/physics-provider neutral. Coordinates follow platformer_motion.hpp:
// +Y points DOWN, so jump and upward Bash use negative Y velocity.
// This is an original configurable approximation, not Moon Studios code or exact tuning.
#include "platformer_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::platformer::ori {

struct Tuning {
    double gravity_up=36.0, gravity_down=52.0, apex_band=2.2, apex_scale=0.45;
    double jump_cut_scale=0.5;
    double wall_slide_speed=5.0, wall_jump_horizontal_speed=9.0, wall_jump_vertical_speed=15.0;
    double bash_speed=23.5, target_deflect_speed=12.0;
    double grapple_reel_speed=18.0, grapple_detach_pop=5.0;
    double launch_speed=20.0, launch_energy_cost=1.0;
    double max_energy=10.0, melee_energy_gain=0.65, spike_energy_cost=2.0;
    double heal_energy_cost=1.0, heal_life_gain=3.0, max_life=120.0;
};

struct CombatState {
    double energy=4.0, life=80.0;
};

struct TargetMotion { double vx=0.0, vy=0.0; };
struct Shards {
    double damage_bonus=0.0;
    double flying_target_bonus=0.0;
    double melee_energy_bonus=0.0;
};

inline bool finite(const Tuning& t) noexcept {
    return std::isfinite(t.gravity_up)&&std::isfinite(t.gravity_down)&&
        std::isfinite(t.apex_band)&&std::isfinite(t.apex_scale)&&
        std::isfinite(t.jump_cut_scale)&&std::isfinite(t.wall_slide_speed)&&
        std::isfinite(t.wall_jump_horizontal_speed)&&std::isfinite(t.wall_jump_vertical_speed)&&
        std::isfinite(t.bash_speed)&&
        std::isfinite(t.target_deflect_speed)&&std::isfinite(t.grapple_reel_speed)&&
        std::isfinite(t.grapple_detach_pop)&&std::isfinite(t.launch_speed)&&
        std::isfinite(t.launch_energy_cost)&&std::isfinite(t.max_energy)&&
        std::isfinite(t.melee_energy_gain)&&std::isfinite(t.spike_energy_cost)&&
        std::isfinite(t.heal_energy_cost)&&std::isfinite(t.heal_life_gain)&&
        std::isfinite(t.max_life)&&t.gravity_up>=0&&t.gravity_down>=0&&
        t.apex_band>=0&&t.apex_scale>=0&&t.jump_cut_scale>=0&&
        t.jump_cut_scale<=1&&t.wall_slide_speed>=0&&
        t.wall_jump_horizontal_speed>=0&&t.wall_jump_vertical_speed>=0&&t.bash_speed>=0&&t.target_deflect_speed>=0&&
        t.grapple_reel_speed>=0&&t.grapple_detach_pop>=0&&t.launch_speed>=0&&t.launch_energy_cost>=0&&
        t.max_energy>=0&&t.melee_energy_gain>=0&&t.spike_energy_cost>=0&&
        t.heal_energy_cost>=0&&t.heal_life_gain>=0&&t.max_life>=0;
}
inline bool finite(const Motion& s) noexcept {
    return std::isfinite(s.x)&&std::isfinite(s.y)&&std::isfinite(s.vx)&&
        std::isfinite(s.vy)&&std::isfinite(s.coyote_left)&&
        std::isfinite(s.jump_buffer_left)&&std::isfinite(s.dash_left);
}
inline bool finite(const CombatState& s,const Tuning& t) noexcept {
    return std::isfinite(s.energy)&&std::isfinite(s.life)&&s.energy>=0&&
        s.energy<=t.max_energy&&s.life>=0&&s.life<=t.max_life;
}

// Uses the existing coyote-time, jump-buffer, double-jump and dash state.
// Vertical integration is replaced by Ori's rise/apex/fall regimes.
// The host must call this with the fixed 1/120 s tick and route the resulting
// desired motion through PhysicsCharacter/PhysicsBridge once per world step.
inline bool step_unchecked(Motion& s,const Tuning& ori,const platformer::Tuning& base,
                 Input input,bool jump_released,double dt) noexcept {
    if(!finite(ori)||!finite(s)||!std::isfinite(dt)||dt<=0||dt>0.05||
       !std::isfinite(input.move)||!std::isfinite(base.run_speed)||
       !std::isfinite(base.acceleration)||!std::isfinite(base.jump_speed)||
       !std::isfinite(base.max_fall_speed)||base.max_fall_speed<0||
       !std::isfinite(base.coyote_seconds)||!std::isfinite(base.jump_buffer_seconds)||
       !std::isfinite(base.dash_speed)||!std::isfinite(base.dash_seconds)||
       base.run_speed<0||base.acceleration<0||base.jump_speed<0||
       base.coyote_seconds<0||base.jump_buffer_seconds<0||base.dash_speed<0||
       base.dash_seconds<0) return false;

    const double dir=std::clamp(input.move,-1.0,1.0);
    if(s.grounded) {
        s.coyote_left=base.coyote_seconds;
        s.double_jump_available=s.has_double_jump;
        s.can_dash=true;
    } else {
        s.coyote_left=mtb::gameplay::count_down(s.coyote_left,dt);
    }
    s.jump_buffer_left=input.jump_pressed?base.jump_buffer_seconds:
        mtb::gameplay::count_down(s.jump_buffer_left,dt);

    if(input.dash_pressed&&s.can_dash&&s.dash_left<=0&&dir!=0) {
        s.can_dash=false; s.dash_left=base.dash_seconds;
        s.vx=dir*base.dash_speed; s.vy=0;
    }
    if(s.dash_left>0) {
        s.dash_left=mtb::gameplay::count_down(s.dash_left,dt);
    } else {
        const double target=dir*base.run_speed;
        s.vx+=std::clamp(target-s.vx,-base.acceleration*dt,base.acceleration*dt);
        if(s.jump_buffer_left>0&&(s.grounded||s.coyote_left>0||s.double_jump_available)) {
            const bool air_jump=!s.grounded&&s.coyote_left<=0;
            if(air_jump)s.double_jump_available=false;
            s.vy=-base.jump_speed; s.grounded=false;
            s.coyote_left=0; s.jump_buffer_left=0;
        }
        if(jump_released&&s.vy<0)
            s.vy=std::max(s.vy,-base.jump_speed*ori.jump_cut_scale);
        // Down-positive coordinates: rising is negative vy, falling positive.
        if(std::abs(s.vy)<=ori.apex_band)
            s.vy+=ori.gravity_up*ori.apex_scale*dt;
        else if(s.vy<0)
            s.vy+=ori.gravity_up*dt;
        else
            s.vy+=ori.gravity_down*dt;
        s.vy=std::min(base.max_fall_speed,s.vy);
    }
    s.x+=s.vx*dt; s.y+=s.vy*dt;
    return finite(s);
}
inline bool step(Motion& state,const Tuning& ori,const ::mtb::platformer::Tuning& base,
                 ::mtb::platformer::Input input,bool jump_released,double dt) noexcept {
    Motion candidate=state;
    if(!step_unchecked(candidate,ori,base,input,jump_released,dt))return false;
    state=candidate;
    return true;
}

// Convert the existing stage resolver's side-hit flags into a wall normal.
 // hit_left means the character contacted a wall on its left; hit_right means
 // the wall is on its right. Simultaneous side hits are ambiguous and rejected.
inline bool wall_normal_from_resolution(bool hit_left,bool hit_right,int& normal_x) noexcept {
    if(hit_left==hit_right)return false;
    normal_x=hit_left?1:-1;
    return true;
}

// Contact is supplied by the host's collision query; normal_x is +1 for a
// wall on the left and -1 for a wall on the right. No geometry is guessed here.
inline bool wall_slide(Motion& player,bool touching_wall,int normal_x,
                       const Tuning& t) noexcept {
    if(!finite(t)||!finite(player)||normal_x < -1||normal_x > 1)return false;
    if(!touching_wall||normal_x==0||player.grounded)return true;
    Motion next=player;
    // Engine coordinates are Y-down: only limit downward speed. Preserve
    // upward velocity so a rising character is not pulled back toward the wall.
    next.vy=(std::min)(next.vy,t.wall_slide_speed);
    next.grounded=false;
    if(!finite(next))return false;
    player=next;
    return true;
}
inline bool wall_jump(Motion& player,bool touching_wall,int normal_x,
                      const Tuning& t) noexcept {
    if(!finite(t)||!finite(player)||normal_x < -1||normal_x > 1)return false;
    if(!touching_wall||normal_x==0||player.grounded)return false;
    Motion next=player;
    next.vx=static_cast<double>(normal_x)*t.wall_jump_horizontal_speed;
    next.vy=-t.wall_jump_vertical_speed;
    next.grounded=false;
    next.coyote_left=0;
    next.jump_buffer_left=0;
    if(!finite(next))return false;
    player=next;
    return true;
}

// Input aim is expressed in conventional Cartesian coordinates (Y up).
// Convert its Y component for the engine's down-positive platform coordinates.
inline bool bash_release(Motion& player,TargetMotion& target,
                         double aim_x,double aim_y,const Tuning& t) noexcept {
    if(!finite(t)||!finite(player)||!std::isfinite(target.vx)||
       !std::isfinite(target.vy)||!std::isfinite(aim_x)||!std::isfinite(aim_y))
        return false;
    const double n=std::hypot(aim_x,aim_y);
    if(!std::isfinite(n)||n<1e-9)return false;
    const double ux=aim_x/n, uy=aim_y/n;
    Motion next_player=player;
    TargetMotion next_target=target;
    next_player.vx=ux*t.bash_speed; next_player.vy=-uy*t.bash_speed;
    next_target.vx=-ux*t.target_deflect_speed; next_target.vy=uy*t.target_deflect_speed;
    next_player.grounded=false; next_player.coyote_left=0;
    next_player.double_jump_available=next_player.has_double_jump;
    next_player.can_dash=true; next_player.dash_left=0;
    if(!finite(next_player)||!std::isfinite(next_target.vx)||!std::isfinite(next_target.vy))return false;
    player=next_player; target=next_target;
    return true;
}

inline bool launch(Motion& player,CombatState& combat,double dx,double dy,
                   const Tuning& t) noexcept {
    if(!finite(t)||!finite(player)||!finite(combat,t)||
       !std::isfinite(dx)||!std::isfinite(dy)||combat.energy<t.launch_energy_cost)
        return false;
    const double n=std::hypot(dx,dy);
    if(!std::isfinite(n)||n<1e-9)return false;
    CombatState next_combat=combat;
    Motion next_player=player;
    next_combat.energy-=t.launch_energy_cost;
    next_player.vx=dx/n*t.launch_speed; next_player.vy=-dy/n*t.launch_speed;
    next_player.grounded=false; next_player.coyote_left=0;
    if(!finite(next_player)||!finite(next_combat,t))return false;
    combat=next_combat; player=next_player;
    return true;
}

inline bool grapple_reel(Motion& player,double anchor_x,double anchor_y,
                         double dt,const Tuning& t) noexcept {
    if(!finite(t)||!finite(player)||!std::isfinite(anchor_x)||
       !std::isfinite(anchor_y)||!std::isfinite(dt)||dt<=0||dt>0.05)
        return false;
    const double dx=anchor_x-player.x,dy=anchor_y-player.y;
    const double n=std::hypot(dx,dy);
    if(!std::isfinite(n))return false;
    if(n<1e-9)return true;
    const double distance=std::min(n,t.grapple_reel_speed*dt);
    Motion next=player;
    next.x+=dx/n*distance; next.y+=dy/n*distance;
    next.grounded=false;
    if(!finite(next))return false;
    player=next;
    return true;
}
inline bool grapple_detach(Motion& player,const Tuning& t) noexcept {
    if(!finite(t)||!finite(player))return false;
    player.vy=-t.grapple_detach_pop; player.grounded=false; return true;
}

inline bool valid_damage_input(double base,double combo,const Shards& shards,
                               double crit,bool flying) noexcept {
    if(!std::isfinite(base)||!std::isfinite(combo)||!std::isfinite(crit)||
       !std::isfinite(shards.damage_bonus)||!std::isfinite(shards.flying_target_bonus)||
       base<0||combo<0||crit<0)return false;
    const double multiplier=std::max(0.0,1.0+shards.damage_bonus+
        (flying?shards.flying_target_bonus:0.0));
    return std::isfinite(base*combo*multiplier*crit);
}
inline double damage(double base,double combo,const Shards& shards,
                     double crit=1.0,bool flying=false) noexcept {
    if(!valid_damage_input(base,combo,shards,crit,flying))return 0;
    const double multiplier=std::max(0.0,1.0+shards.damage_bonus+
        (flying?shards.flying_target_bonus:0.0));
    return std::floor(base*combo*multiplier*crit);
}
inline bool melee_hit(CombatState& c,double base,double combo,const Shards& shards,
                     double& target_hp,const Tuning& t,bool flying=false) noexcept {
    if(!finite(t)||!finite(c,t)||!std::isfinite(target_hp)||target_hp<=0||
       !valid_damage_input(base,combo,shards,1.0,flying)||
       !std::isfinite(shards.melee_energy_bonus)||shards.melee_energy_bonus < -1.0)return false;
    const double next_hp=std::max(0.0,target_hp-damage(base,combo,shards,1.0,flying));
    const double next_energy=std::min(t.max_energy,c.energy+t.melee_energy_gain*
                                      (1.0+shards.melee_energy_bonus));
    if(!std::isfinite(next_hp)||!std::isfinite(next_energy))return false;
    target_hp=next_hp; c.energy=next_energy;
    return true;
}
inline bool spike(CombatState& c,double base,const Shards& shards,double& target_hp,
                  const Tuning& t,bool flying=false) noexcept {
    if(!finite(t)||!finite(c,t)||!std::isfinite(target_hp)||target_hp<=0||
       !valid_damage_input(base,1.0,shards,1.0,flying)||
       c.energy<t.spike_energy_cost)return false;
    const double next_hp=std::max(0.0,target_hp-damage(base,1.0,shards,1.0,flying));
    const double next_energy=c.energy-t.spike_energy_cost;
    if(!std::isfinite(next_hp)||!std::isfinite(next_energy))return false;
    target_hp=next_hp; c.energy=next_energy; return true;
}
inline bool regenerate(CombatState& c,const Tuning& t) noexcept {
    if(!finite(t)||!finite(c,t)||c.energy<t.heal_energy_cost)return false;
    c.energy-=t.heal_energy_cost;
    c.life=std::min(t.max_life,c.life+t.heal_life_gain); return true;
}
} // namespace mtb::platformer::ori
