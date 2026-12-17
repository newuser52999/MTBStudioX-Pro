#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::fps {

// Abstract game values, independent of any real-world injury model.
struct VitalsRules {
    double maximum_health = 100.0;
    double maximum_shield = 0.0;
    double shield_recharge_per_second = 0.0;
    std::uint32_t shield_recharge_delay_ms = 0;
    std::uint32_t respawn_delay_ms = 3000;
    std::uint32_t spawn_protection_ms = 0;
    bool respawn_enabled = true;

    [[nodiscard]] bool valid() const noexcept {
        const auto bounded = [](double x,double min) {
            return std::isfinite(x) && x >= min && x <= 1000000.0;
        };
        return bounded(maximum_health,1.0) && bounded(maximum_shield,0.0) &&
               bounded(shield_recharge_per_second,0.0) &&
               shield_recharge_delay_ms <= 600000U &&
               respawn_delay_ms <= 600000U && spawn_protection_ms <= 600000U;
    }
};

enum class VitalHitStatus : std::uint8_t {
    Invalid, IgnoredEliminated, IgnoredProtected, Applied, Eliminated
};
struct VitalHitResult {
    VitalHitStatus status = VitalHitStatus::Invalid;
    double shield_removed = 0.0;
    double health_removed = 0.0;
};
struct VitalsSnapshot {
    double health = 100.0;
    double shield = 0.0;
    std::uint32_t recharge_wait_ms = 0;
    std::uint32_t respawn_wait_ms = 0;
    std::uint32_t protection_ms = 0;
    bool eliminated = false;
};

class PlayerVitals final {
    VitalsRules rules_{};
    VitalsSnapshot state_{};

    void reset_life() noexcept {
        state_={rules_.maximum_health,rules_.maximum_shield,0U,0U,
                rules_.spawn_protection_ms,false};
    }
    static void decrement(std::uint32_t& value,std::uint32_t elapsed) noexcept {
        value -= (std::min)(value,elapsed);
    }
public:
    [[nodiscard]] const VitalsRules& rules() const noexcept { return rules_; }
    [[nodiscard]] VitalsSnapshot snapshot() const noexcept { return state_; }

    // Explicitly begins a new match/life configuration. Invalid rules leave
    // the previous match intact. Not a mid-match rules migration API.
    [[nodiscard]] bool configure_new_match(const VitalsRules& rules) noexcept {
        if (!rules.valid()) return false;
        rules_=rules; reset_life(); return true;
    }

    // Restore a trusted saved snapshot under the already configured rules.
    // Reject impossible state combinations before changing the live player.
    [[nodiscard]] bool restore_snapshot(const VitalsSnapshot& candidate) noexcept {
        if (!std::isfinite(candidate.health) || !std::isfinite(candidate.shield) ||
            candidate.health < 0.0 || candidate.health > rules_.maximum_health ||
            candidate.shield < 0.0 || candidate.shield > rules_.maximum_shield ||
            candidate.recharge_wait_ms > rules_.shield_recharge_delay_ms ||
            candidate.respawn_wait_ms > rules_.respawn_delay_ms ||
            candidate.protection_ms > rules_.spawn_protection_ms ||
            (rules_.maximum_shield == 0.0 && candidate.recharge_wait_ms != 0U))
            return false;
        if (candidate.eliminated) {
            if (candidate.health != 0.0 || candidate.shield != 0.0 ||
                candidate.recharge_wait_ms != 0U || candidate.protection_ms != 0U)
                return false;
        } else if (candidate.health <= 0.0 || candidate.respawn_wait_ms != 0U ||
                   (candidate.protection_ms != 0U && candidate.recharge_wait_ms != 0U)) {
            return false;
        }
        state_=candidate;
        return true;
    }

    // Positive, finite abstract hit amount. Shield absorbs first. Returns only
    // the actual points removed, excluding any excess beyond remaining health.
    [[nodiscard]] VitalHitResult apply_hit(double amount) noexcept {
        if (!std::isfinite(amount) || amount <= 0.0) return {};
        if (state_.eliminated) return {VitalHitStatus::IgnoredEliminated,0,0};
        if (state_.protection_ms != 0U) return {VitalHitStatus::IgnoredProtected,0,0};
        const double shield_loss=(std::min)(state_.shield,amount);
        const double health_loss=(std::min)(state_.health,amount-shield_loss);
        state_.shield-=shield_loss;
        state_.health-=health_loss;
        if (rules_.maximum_shield>0.0)
            state_.recharge_wait_ms=rules_.shield_recharge_delay_ms;
        if (state_.health == 0.0) {
            state_.eliminated=true;
            state_.respawn_wait_ms=rules_.respawn_delay_ms;
            state_.recharge_wait_ms=0U;
            state_.protection_ms=0U;
            return {VitalHitStatus::Eliminated,shield_loss,health_loss};
        }
        return {VitalHitStatus::Applied,shield_loss,health_loss};
    }

    // Returns points restored; a pickup cannot revive an eliminated player.
    [[nodiscard]] double restore_health(double amount) noexcept {
        if (!std::isfinite(amount) || amount <= 0.0 || state_.eliminated) return 0.0;
        const double restored=(std::min)(amount,rules_.maximum_health-state_.health);
        state_.health+=restored;
        return restored;
    }
    [[nodiscard]] double restore_shield(double amount) noexcept {
        if (!std::isfinite(amount) || amount <= 0.0 || state_.eliminated) return 0.0;
        const double restored=(std::min)(amount,rules_.maximum_shield-state_.shield);
        state_.shield+=restored;
        return restored;
    }

    // Millisecond simulation clock, supplied by the match host. Pause simply
    // stops calling tick. Only time beyond the recharge delay restores shield.
    [[nodiscard]] bool tick(std::uint32_t elapsed_ms) noexcept {
        if (elapsed_ms>1000U) return false;
        if (state_.eliminated) {
            decrement(state_.respawn_wait_ms,elapsed_ms);
            return true;
        }
        decrement(state_.protection_ms,elapsed_ms);
        const auto waiting=(std::min)(state_.recharge_wait_ms,elapsed_ms);
        state_.recharge_wait_ms-=waiting;
        const auto active_ms=elapsed_ms-waiting;
        if (active_ms != 0U && rules_.shield_recharge_per_second>0.0) {
            const double charge=rules_.shield_recharge_per_second*
                                (static_cast<double>(active_ms)/1000.0);
            state_.shield += (std::min)(charge,rules_.maximum_shield-state_.shield);
        }
        return true;
    }
    [[nodiscard]] bool can_respawn() const noexcept {
        return rules_.respawn_enabled && state_.eliminated && state_.respawn_wait_ms==0U;
    }
    // Spawn selection/collision is owned by the match/world, not this module.
    // Call only after the host has selected a valid spawn.
    [[nodiscard]] bool respawn() noexcept {
        if (!can_respawn()) return false;
        reset_life(); return true;
    }
};

} // namespace mtb::fps
