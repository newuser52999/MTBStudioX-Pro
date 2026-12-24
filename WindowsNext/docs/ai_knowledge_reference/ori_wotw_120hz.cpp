// MTBStudioX Pro — Ori-inspired 120 Hz movement/combat reference
// Project V9 | C++20 | deterministic CPU reference | no CUDA / third-party code
// Design model only: not Moon Studios source and not verified game constants.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace mtb::ori {
inline constexpr double kDt = 1.0 / 120.0;
inline constexpr double kPi = 3.14159265358979323846;

struct Vec2 {
    double x{}, y{};
    Vec2 operator+(Vec2 b) const noexcept { return {x+b.x,y+b.y}; }
    Vec2 operator-(Vec2 b) const noexcept { return {x-b.x,y-b.y}; }
    Vec2 operator*(double s) const noexcept { return {x*s,y*s}; }
    double length() const noexcept { return std::hypot(x,y); }
    bool finite() const noexcept { return std::isfinite(x)&&std::isfinite(y); }
    Vec2 normalized() const noexcept {
        const double n=length(); return n>1e-12 ? Vec2{x/n,y/n} : Vec2{};
    }
};

struct Config {
    double gravity_up=36.0, gravity_down=52.0, apex_band=2.2;
    double apex_scale=0.45, terminal_fall=26.0, jump_cut_scale=0.5;
    double ground_accel=85.0, air_accel=58.0, max_run_speed=11.5;
    double jump_speed=16.5, double_jump_speed=15.0;
    double bash_speed=23.5, target_deflect_speed=12.0;
    double grapple_reel_speed=18.0, grapple_detach_pop=5.0;
    double launch_speed=20.0;
    double max_energy=10.0, melee_energy_gain=0.65;
    double spike_cost=2.0, heal_cost=1.0;
    double heal_life_gain=3.0, max_life=120.0;
};

struct Player {
    Vec2 position{}, velocity{};
    bool grounded=true, bash_aiming=false, grappling=false;
    int air_jumps=1, air_dashes=1;
    double energy=4.0, life=80.0;
};

struct Target { Vec2 velocity{}; };
struct Shards {
    double damage_bonus=0.0;     // additive fractions, e.g. 0.35
    double incoming_damage_bonus=0.0;
    double flying_target_bonus=0.0;
    double melee_energy_bonus=0.0;
};

class Simulation {
public:
    explicit Simulation(Config c={}) : cfg(c) {}
    Config cfg;

    bool step(Player& p, double move_axis, bool jump_pressed,
              bool jump_released, double dt=kDt) const noexcept {
        if (!valid(p) || !std::isfinite(move_axis) || !std::isfinite(dt) ||
            dt<=0.0 || dt>0.05 || move_axis < -1.0 || move_axis > 1.0)
            return false;
        const double target=move_axis*cfg.max_run_speed;
        const double accel=(p.grounded?cfg.ground_accel:cfg.air_accel)*dt;
        p.velocity.x = approach(p.velocity.x,target,accel);
        if (jump_pressed) {
            if (p.grounded) { p.velocity.y=cfg.jump_speed; p.grounded=false; }
            else if (p.air_jumps>0) { p.velocity.y=cfg.double_jump_speed; --p.air_jumps; }
        }
        if (!p.grounded) {
            if (jump_released && p.velocity.y>0.0)
                p.velocity.y=std::min(p.velocity.y*cfg.jump_cut_scale,p.velocity.y);
            if (std::abs(p.velocity.y)<=cfg.apex_band)
                p.velocity.y-=cfg.gravity_up*cfg.apex_scale*dt;
            else if (p.velocity.y>0.0)
                p.velocity.y-=cfg.gravity_up*dt;
            else
                p.velocity.y=std::max(-cfg.terminal_fall,p.velocity.y-cfg.gravity_down*dt);
        }
        p.position=p.position+p.velocity*dt;
        if (p.position.y<=0.0 && p.velocity.y<=0.0) {
            p.position.y=0.0; p.velocity.y=0.0; p.grounded=true;
            p.air_jumps=1; p.air_dashes=1;
        }
        return p.position.finite() && p.velocity.finite();
    }

    // Begin/end aim pause is controlled by the caller's fixed-step scheduler.
    // During aim, do not call step() for the frozen world; only update aim input.
    bool bash_release(Player& p, Target& target, Vec2 aim_unit) const noexcept {
        if (!valid(p)||!target.velocity.finite()||!aim_unit.finite()) return false;
        const double len=aim_unit.length();
        if (len<1e-9 || !std::isfinite(cfg.bash_speed) ||
            !std::isfinite(cfg.target_deflect_speed)) return false;
        const Vec2 u=aim_unit*(1.0/len);
        p.velocity=u*cfg.bash_speed;
        target.velocity=u*(-cfg.target_deflect_speed);
        p.grounded=false; p.air_jumps=1; p.air_dashes=1; p.bash_aiming=false;
        return true;
    }

    bool launch(Player& p, Vec2 direction) const noexcept {
        if (!valid(p)||!direction.finite()||p.energy<1.0) return false;
        const double len=direction.length();
        if (len<1e-9) return false;
        p.energy-=1.0; p.velocity=direction*(cfg.launch_speed/len);
        p.grounded=false; return true;
    }

    bool grapple_step(Player& p, Vec2 anchor, bool detach, double dt=kDt) const noexcept {
        if (!valid(p)||!anchor.finite()||!std::isfinite(dt)||dt<=0.0||dt>0.05) return false;
        const Vec2 delta=anchor-p.position;
        const double dist=delta.length();
        if (detach) {
            p.grappling=false; p.velocity.y=std::max(p.velocity.y,cfg.grapple_detach_pop);
            p.grounded=false; return true;
        }
        if (dist<1e-6) { p.grappling=false; return true; }
        p.grappling=true;
        const double travel=std::min(dist,cfg.grapple_reel_speed*dt);
        p.position=p.position+delta*(travel/dist);
        return p.position.finite();
    }

    static double damage(double base, double combo, const Shards& s,
                         double crit=1.0, bool flying=false) noexcept {
        if (!std::isfinite(base)||!std::isfinite(combo)||!std::isfinite(crit)||
            !std::isfinite(s.damage_bonus)||!std::isfinite(s.flying_target_bonus)||
            base<0||combo<0||crit<0) return 0.0;
        const double mult=std::max(0.0,1.0+s.damage_bonus+
            (flying?s.flying_target_bonus:0.0));
        return std::floor(base*combo*mult*crit);
    }

    bool melee_hit(Player& p, double base, double combo, const Shards& s,
                   double& target_hp, bool flying=false) const noexcept {
        if (!valid(p)||!std::isfinite(target_hp)||target_hp<0.0) return false;
        const double d=damage(base,combo,s,1.0,flying);
        if (!std::isfinite(d)) return false;
        target_hp=std::max(0.0,target_hp-d);
        const double gain=cfg.melee_energy_gain*(1.0+s.melee_energy_bonus);
        p.energy=std::clamp(p.energy+gain,0.0,cfg.max_energy);
        return true;
    }

    bool cast_spike(Player& p, double base, const Shards& s,
                    double& target_hp, bool flying=false) const noexcept {
        if (!valid(p)||p.energy<cfg.spike_cost||!std::isfinite(target_hp)||target_hp<0)
            return false;
        const double d=damage(base,1.0,s,1.0,flying);
        p.energy-=cfg.spike_cost; target_hp=std::max(0.0,target_hp-d);
        return true;
    }

    bool regenerate(Player& p) const noexcept {
        if (!valid(p)||p.energy<cfg.heal_cost) return false;
        p.energy-=cfg.heal_cost;
        p.life=std::min(cfg.max_life,p.life+cfg.heal_life_gain);
        return true;
    }

private:
    static double approach(double x,double target,double step) noexcept {
        return x<target?std::min(target,x+step):std::max(target,x-step);
    }
    bool valid(const Player& p) const noexcept {
        return p.position.finite()&&p.velocity.finite()&&
            std::isfinite(p.energy)&&std::isfinite(p.life)&&
            std::isfinite(cfg.gravity_up)&&std::isfinite(cfg.gravity_down)&&
            std::isfinite(cfg.apex_band)&&std::isfinite(cfg.apex_scale)&&
            std::isfinite(cfg.terminal_fall)&&std::isfinite(cfg.max_energy)&&
            cfg.gravity_up>=0&&cfg.gravity_down>=0&&cfg.apex_band>=0&&
            cfg.apex_scale>=0&&cfg.terminal_fall>0&&cfg.max_energy>=0&&
            p.energy>=0&&p.energy<=cfg.max_energy&&p.life>=0;
    }
};
} // namespace mtb::ori

#ifndef MTB_ORI_NO_MAIN
#include <cassert>
int main() {
    using namespace mtb::ori;
    Simulation sim; Player p; Target target; Shards shards;
    double hp=1800.0;
    double peak=0.0;
    for(int t=0;t<360;++t) {
        assert(sim.step(p,1.0,t==10,false));
        if(t==75) assert(sim.bash_release(p,target,{0.5,0.8660254037844386}));
        peak=std::max(peak,p.position.y);
        if(t==120) assert(sim.melee_hit(p,28.0,1.0,shards,hp));
        if(t==145) assert(sim.melee_hit(p,28.0,1.0,shards,hp));
        if(t==175) assert(sim.melee_hit(p,28.0,1.45,shards,hp));
        if(t==200) assert(sim.cast_spike(p,165.0,shards,hp));
    }
    Player healer; healer.energy=2.0;
    assert(sim.regenerate(healer));
    assert(healer.life==83.0);
    Player launcher; assert(sim.launch(launcher,{3.0,4.0}));
    assert(std::abs(launcher.velocity.length()-20.0)<1e-9);
    Player grappler; assert(sim.grapple_step(grappler,{10.0,0.0},false));
    assert(grappler.grappling && grappler.position.x>0.0);
    assert(sim.grapple_step(grappler,{10.0,0.0},true));
    Shards flying_shard; flying_shard.damage_bonus=0.35; flying_shard.flying_target_bonus=0.25;
    assert(Simulation::damage(100.0,1.0,flying_shard,1.0,true)==160.0);
    assert(peak>=0.0 && hp>=0.0 && target.velocity.finite());
    Player invalid; assert(!sim.step(invalid,2.0,false,false));
    return 0;
}
#endif
