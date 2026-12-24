#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>

enum class CombatAction : std::uint8_t { Guard, DodgeLeft, DodgeRight, Counter, Attack, Retreat, None };

struct CombatObservation {
    std::uint16_t threat_time_ticks=0;       // 0..120; 120 Hz ticks until predicted impact
    std::uint16_t threat_damage=0;            // normalized game damage units
    std::int16_t threat_bearing_millirad=0;   // signed relative bearing
    std::uint16_t distance_cm=0;
    std::uint16_t player_health_permille=1000;
    std::uint16_t stamina_permille=1000;
    std::uint16_t guard_cooldown_ticks=0;
    std::uint16_t dodge_cooldown_ticks=0;
    std::uint16_t counter_window_ticks=0;
    bool attack_in_range=false;
    bool ally_in_left_lane=false;
    bool ally_in_right_lane=false;
    bool target_vulnerable=false;
};

struct CombatDecision {
    CombatAction action=CombatAction::None;
    std::int32_t score=std::numeric_limits<std::int32_t>::min();
    std::uint16_t urgency_permille=0;
    bool valid=false;
};

class DeterministicCombatDecision {
public:
    static constexpr std::uint16_t ReactionHorizonTicks=36; // 300 ms
    static constexpr std::uint16_t CriticalImpactTicks=8;  // 66.7 ms
    static constexpr std::uint16_t MinDodgeStamina=180;

    CombatDecision choose(const CombatObservation& o) const {
        if(o.threat_time_ticks>120 || o.player_health_permille>1000 ||
           o.stamina_permille>1000 || o.threat_bearing_millirad < -3142 ||
           o.threat_bearing_millirad > 3142) return {};

        CombatDecision best{};
        const std::uint16_t urgency = o.threat_damage==0 ? 0 :
            static_cast<std::uint16_t>(1000 - (o.threat_time_ticks>=ReactionHorizonTicks
                ? 0 : (o.threat_time_ticks*1000/ReactionHorizonTicks)));
        best.urgency_permille=urgency;

        // No incoming threat: choose a safe, useful action, never invent an attack outside range.
        if(o.threat_damage==0 || o.threat_time_ticks>ReactionHorizonTicks) {
            if(o.target_vulnerable && o.attack_in_range) return {CombatAction::Attack,500,0,true};
            return {CombatAction::None,0,0,true};
        }

        const bool critical=o.threat_time_ticks<=CriticalImpactTicks;
        const std::int32_t damage=static_cast<std::int32_t>(o.threat_damage);
        const std::int32_t healthRisk=(o.player_health_permille<250)?250:0;

        // Score candidates with integer arithmetic only. Higher score wins.
        auto consider=[&](CombatAction action,std::int32_t score) {
            if(!best.valid || score>best.score) {
                best.action=action; best.score=score; best.valid=true;
            }
        };

        if(o.guard_cooldown_ticks==0) {
            const std::int32_t guardScore=damage*2 + urgency/4 + healthRisk
                - (critical?0:35);
            consider(CombatAction::Guard,guardScore);
        }

        if(o.dodge_cooldown_ticks==0 && o.stamina_permille>=MinDodgeStamina) {
            const bool leftSafe=!o.ally_in_left_lane;
            const bool rightSafe=!o.ally_in_right_lane;
            if(leftSafe) {
                const std::int32_t directional=(o.threat_bearing_millirad>0)?90:0;
                consider(CombatAction::DodgeLeft,damage*2+urgency/3+directional
                         +(critical?100:0)-static_cast<std::int32_t>(1000-o.stamina_permille)/8);
            }
            if(rightSafe) {
                const std::int32_t directional=(o.threat_bearing_millirad<0)?90:0;
                consider(CombatAction::DodgeRight,damage*2+urgency/3+directional
                         +(critical?100:0)-static_cast<std::int32_t>(1000-o.stamina_permille)/8);
            }
        }

        if(o.counter_window_ticks>0 && o.attack_in_range) {
            consider(CombatAction::Counter,damage*2+urgency/2+180);
        }

        if(o.target_vulnerable && o.attack_in_range && !critical) {
            consider(CombatAction::Attack,120+urgency/5);
        }

        if(o.distance_cm<250 && !critical) {
            consider(CombatAction::Retreat,urgency/3+damage/2);
        }

        return best;
    }
};

int main() {
    DeterministicCombatDecision ai{};
    CombatObservation imminent{};
    imminent.threat_time_ticks=4;
    imminent.threat_damage=300;
    imminent.threat_bearing_millirad=900;
    imminent.stamina_permille=800;
    imminent.ally_in_left_lane=true;
    auto d1=ai.choose(imminent);
    if(!d1.valid || d1.action==CombatAction::DodgeLeft) return EXIT_FAILURE;

    CombatObservation counter=imminent;
    counter.counter_window_ticks=5;
    counter.attack_in_range=true;
    auto d2=ai.choose(counter);
    if(!d2.valid || d2.action!=CombatAction::Counter) return EXIT_FAILURE;

    CombatObservation idle{};
    idle.threat_damage=0;
    idle.target_vulnerable=true;
    idle.attack_in_range=true;
    auto d3=ai.choose(idle);
    if(!d3.valid || d3.action!=CombatAction::Attack) return EXIT_FAILURE;

    CombatObservation invalid{};
    invalid.player_health_permille=1001;
    if(ai.choose(invalid).valid) return EXIT_FAILURE;

    CombatObservation blocked{};
    blocked.threat_time_ticks=3;
    blocked.threat_damage=250;
    blocked.stamina_permille=100;
    blocked.ally_in_left_lane=true;
    blocked.ally_in_right_lane=true;
    auto d4=ai.choose(blocked);
    if(!d4.valid || d4.action==CombatAction::DodgeLeft ||
       d4.action==CombatAction::DodgeRight) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
