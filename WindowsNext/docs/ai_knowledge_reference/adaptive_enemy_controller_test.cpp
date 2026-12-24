#include <algorithm>
#include <cstdint>
#include <cstdlib>

enum class EnemyMode : std::uint8_t { Patrol, Investigate, Engage, Search, Retreat };
enum class EnemyAction : std::uint8_t { PatrolRoute, MoveToLastKnown, PursueTarget, Attack, TakeCover, SearchArea, Regroup };

struct EnemyObservation {
    std::uint32_t tick=0;
    std::uint16_t distance_cm=0;
    std::uint16_t health_permille=1000;
    std::uint16_t ally_count_nearby=0;
    std::uint16_t target_noise_permille=0;
    bool target_visible=false;
    bool target_in_attack_range=false;
    bool has_cover=false;
    bool objective_defended=false;
};

struct EnemyDecision {
    EnemyMode mode=EnemyMode::Patrol;
    EnemyAction action=EnemyAction::PatrolRoute;
    std::uint16_t awareness_permille=0;
    std::uint16_t aggression_permille=500;
    bool target_memory_valid=false;
};

class AdaptiveEnemyController {
public:
    static constexpr std::uint32_t MemoryTicks=600; // 5 s at 120 Hz
    static constexpr std::uint16_t EngageDistanceCm=1800;
    static constexpr std::uint16_t LowHealthPermille=250;

    EnemyDecision update(const EnemyObservation& o) {
        if(o.health_permille>1000 || o.target_noise_permille>1000) return last_decision_;

        if(o.target_visible) {
            last_seen_tick_=o.tick;
            last_seen_distance_cm_=o.distance_cm;
            memory_valid_=true;
            awareness_=1000;
        } else if(o.target_noise_permille>0) {
            awareness_=static_cast<std::uint16_t>(std::min<int>(1000,
                awareness_ + o.target_noise_permille/3));
        } else if(awareness_>0) {
            awareness_=static_cast<std::uint16_t>(awareness_>4?awareness_-4:0);
        }

        const bool memory_fresh=memory_valid_ && o.tick>=last_seen_tick_ &&
            (o.tick-last_seen_tick_)<=MemoryTicks;
        if(memory_valid_ && !memory_fresh) {
            memory_valid_=false;
            awareness_=static_cast<std::uint16_t>(awareness_/2);
        }

        EnemyDecision d{};
        d.awareness_permille=awareness_;
        d.aggression_permille=aggression_;
        d.target_memory_valid=memory_fresh;

        if(o.health_permille<=LowHealthPermille && o.ally_count_nearby==0 && o.has_cover) {
            d.mode=EnemyMode::Retreat;
            d.action=EnemyAction::TakeCover;
        } else if(o.target_visible && o.target_in_attack_range) {
            d.mode=EnemyMode::Engage;
            d.action=EnemyAction::Attack;
        } else if(o.target_visible && o.distance_cm<=EngageDistanceCm) {
            d.mode=EnemyMode::Engage;
            d.action=EnemyAction::PursueTarget;
        } else if(o.target_visible) {
            d.mode=EnemyMode::Investigate;
            d.action=EnemyAction::MoveToLastKnown;
        } else if(memory_fresh && awareness_>=250) {
            d.mode=EnemyMode::Search;
            d.action=EnemyAction::SearchArea;
        } else if(awareness_>=150 || o.target_noise_permille>0) {
            d.mode=EnemyMode::Investigate;
            d.action=EnemyAction::MoveToLastKnown;
        } else if(o.objective_defended && o.ally_count_nearby>0) {
            d.mode=EnemyMode::Patrol;
            d.action=EnemyAction::Regroup;
        } else {
            d.mode=EnemyMode::Patrol;
            d.action=EnemyAction::PatrolRoute;
        }

        last_decision_=d;
        return d;
    }

    // Outcome feedback changes only a bounded heuristic parameter; it is not model training.
    void record_encounter(bool objective_success, bool took_damage) {
        if(objective_success && !took_damage) {
            aggression_=static_cast<std::uint16_t>(std::min<int>(900,aggression_+20));
        } else if(!objective_success || took_damage) {
            aggression_=static_cast<std::uint16_t>(aggression_>30?aggression_-30:100);
        }
    }

    void reset() {
        last_seen_tick_=0;
        last_seen_distance_cm_=0;
        awareness_=0;
        aggression_=500;
        memory_valid_=false;
        last_decision_=EnemyDecision{};
    }

    std::uint16_t aggression_permille() const { return aggression_; }

private:
    std::uint32_t last_seen_tick_=0;
    std::uint16_t last_seen_distance_cm_=0;
    std::uint16_t awareness_=0;
    std::uint16_t aggression_=500;
    bool memory_valid_=false;
    EnemyDecision last_decision_{};
};

int main() {
    AdaptiveEnemyController ai{};

    EnemyObservation sight{};
    sight.tick=10;
    sight.distance_cm=1200;
    sight.health_permille=1000;
    sight.target_visible=true;
    sight.target_in_attack_range=false;
    auto d1=ai.update(sight);
    if(d1.mode!=EnemyMode::Engage || d1.action!=EnemyAction::PursueTarget ||
       !d1.target_memory_valid) return EXIT_FAILURE;

    EnemyObservation lost{};
    lost.tick=20;
    lost.target_noise_permille=0;
    auto d2=ai.update(lost);
    if(d2.mode!=EnemyMode::Search || d2.action!=EnemyAction::SearchArea ||
       !d2.target_memory_valid) return EXIT_FAILURE;

    EnemyObservation low_health{};
    low_health.tick=21;
    low_health.health_permille=100;
    low_health.has_cover=true;
    auto d3=ai.update(low_health);
    if(d3.mode!=EnemyMode::Retreat || d3.action!=EnemyAction::TakeCover) return EXIT_FAILURE;

    EnemyObservation stale{};
    stale.tick=700;
    auto d4=ai.update(stale);
    if(d4.target_memory_valid || d4.mode==EnemyMode::Search) return EXIT_FAILURE;

    const auto before=ai.aggression_permille();
    ai.record_encounter(true,false);
    if(ai.aggression_permille()<=before) return EXIT_FAILURE;
    ai.record_encounter(false,true);
    if(ai.aggression_permille()>=before+20) return EXIT_FAILURE;

    ai.reset();
    if(ai.aggression_permille()!=500) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
