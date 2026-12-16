#pragma once

#include <algorithm>
#include <cstdint>

namespace mtb::fps {

// Abstract game-state selection. Perception, navigation, animation and game
// actions are supplied by the host; this module has no real-world sensing.
enum class NpcMode : std::uint8_t { Disabled, Idle, Patrol, Investigate, Engage };
enum class NpcGoalKind : std::uint8_t {
    None, PatrolRoute, ObservedActor, LastSeenActor, InterestMarker
};
struct NpcRules {
    std::uint32_t investigate_ms = 3000;
    std::uint32_t last_seen_ms = 1500;
    [[nodiscard]] bool valid() const noexcept {
        return investigate_ms>0U && investigate_ms<=600000U &&
               last_seen_ms>0U && last_seen_ms<=600000U;
    }
};
struct NpcObservation {
    bool enabled = true;
    std::uint64_t patrol_route_id = 0;
    // Actor must be currently observed by game-owned perception, not a stale ID.
    std::uint64_t observed_actor_id = 0;
    // One-shot marker/event, not a continuously replayed observation.
    std::uint64_t new_interest_marker_id = 0;
    bool arrived_at_previous_goal = false;
};
struct NpcDirective {
    NpcMode mode = NpcMode::Idle;
    NpcGoalKind goal_kind = NpcGoalKind::None;
    std::uint64_t goal_id = 0;
    std::uint32_t remaining_ms = 0;
};

class NpcBehavior final {
    NpcRules rules_{};
    NpcDirective current_{};
    static NpcDirective routine(std::uint64_t route) noexcept {
        return route==0 ? NpcDirective{} :
            NpcDirective{NpcMode::Patrol,NpcGoalKind::PatrolRoute,route,0};
    }
public:
    [[nodiscard]] const NpcRules& rules() const noexcept { return rules_; }
    [[nodiscard]] NpcDirective snapshot() const noexcept { return current_; }
    // A new NPC/session configuration discards prior behavior memory.
    [[nodiscard]] bool configure(const NpcRules& rules) noexcept {
        if (!rules.valid()) return false;
        rules_=rules;current_={};return true;
    }

    // Called at the game's simulation boundary. Newly observed events begin
    // their full timer at that boundary. Only continuing investigations age
    // by elapsed time. Invalid timestep leaves the existing directive intact.
    [[nodiscard]] bool update(const NpcObservation& observation,
                              std::uint32_t elapsed_ms) noexcept {
        if (elapsed_ms>1000U) return false;
        if (!observation.enabled) {
            current_={NpcMode::Disabled,NpcGoalKind::None,0,0};
            return true;
        }
        // A current observation supersedes an old goal or queued marker.
        if (observation.observed_actor_id!=0) {
            current_={NpcMode::Engage,NpcGoalKind::ObservedActor,
                      observation.observed_actor_id,0};
            return true;
        }
        if (observation.new_interest_marker_id!=0) {
            current_={NpcMode::Investigate,NpcGoalKind::InterestMarker,
                      observation.new_interest_marker_id,rules_.investigate_ms};
            return true;
        }
        if (current_.mode==NpcMode::Engage) {
            // Host must use the last observed snapshot, never a hidden actor's
            // live position. Goal ID identifies that snapshot's source only.
            current_={NpcMode::Investigate,NpcGoalKind::LastSeenActor,
                      current_.goal_id,rules_.last_seen_ms};
            return true;
        }
        if (current_.mode==NpcMode::Investigate) {
            if (observation.arrived_at_previous_goal) {
                current_=routine(observation.patrol_route_id);
                return true;
            }
            current_.remaining_ms-=(std::min)(elapsed_ms,current_.remaining_ms);
            if (current_.remaining_ms==0U) current_=routine(observation.patrol_route_id);
            return true;
        }
        current_=routine(observation.patrol_route_id);
        return true;
    }
};

} // namespace mtb::fps
