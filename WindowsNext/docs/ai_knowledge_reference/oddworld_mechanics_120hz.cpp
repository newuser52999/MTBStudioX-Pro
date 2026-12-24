// MTBSTUDIOX PRO — Oddworld-inspired 120 Hz mechanics reference
// Project V9 | C++20 | deterministic CPU reference | no third-party dependencies
// NOTE: These are configurable design models, not recovered proprietary game code
// or verified exact game-balance constants. Preserve this distinction in the
// Hybrid Intelligence knowledge catalogue.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace mtb::oddworld {

inline constexpr double kHz = 120.0;
inline constexpr double kDt = 1.0 / kHz;
inline constexpr std::size_t kCells = 32;

enum class AbeMove : std::uint8_t { Sneak, Walk, Run, Roll, Chant };
enum class MudokonEmotion : std::uint8_t { Normal, Angry, Depressed, Wired, Sick };

struct ThermalConfig {
    double ambient_c = 20.0;
    double diffusivity = 4.5;       // Calibrate for segment spacing and units.
    double brew_heat_rate = 420.0;
    double base_burn_rate = 180.0;
    double cooling_rate = 0.65;
    double evaporation_per_second = 0.04;
    double ignition_c = 160.0;
    double fuel_extinguish = 0.01;
    double brew_heat_scale = 1.0;
};

struct ThermalField {
    std::array<double, kCells> wetness{};
    std::array<double, kCells> temperature{};
    std::array<bool, kCells> burning{};

    void reset(double ambient = 20.0) noexcept {
        wetness.fill(0.0);
        temperature.fill(ambient);
        burning.fill(false);
    }

    bool coat(std::size_t first, std::size_t last) noexcept {
        if (first >= kCells || last >= kCells || first > last) return false;
        for (std::size_t i = first; i <= last; ++i) wetness[i] = 1.0;
        return true;
    }

    bool extinguish(std::size_t center, std::size_t radius,
                    int& water_bottles, double ambient) noexcept {
        if (center >= kCells || water_bottles <= 0 || !std::isfinite(ambient))
            return false;
        --water_bottles;
        const std::size_t lo = center > radius ? center - radius : 0;
        const std::size_t hi = std::min(kCells - 1, center + std::min(radius, kCells - 1));
        for (std::size_t i = lo; i <= hi; ++i) {
            wetness[i] = 0.0;
            temperature[i] = ambient;
            burning[i] = false;
        }
        return true;
    }

    // Explicit 1-D diffusion is stable only under a timestep/spacing bound.
    // With unit segment spacing, require diffusivity * dt <= 0.5.
    bool step(const ThermalConfig& c, double dt = kDt) noexcept {
        if (!std::isfinite(dt) || dt <= 0.0 ||
            !std::isfinite(c.ambient_c) || !std::isfinite(c.diffusivity) ||
            !std::isfinite(c.brew_heat_rate) || !std::isfinite(c.base_burn_rate) ||
            !std::isfinite(c.cooling_rate) || !std::isfinite(c.evaporation_per_second) ||
            !std::isfinite(c.ignition_c) || !std::isfinite(c.fuel_extinguish) ||
            !std::isfinite(c.brew_heat_scale) || c.diffusivity < 0.0 ||
            c.diffusivity * dt > 0.5 || c.brew_heat_rate < 0.0 ||
            c.base_burn_rate < 0.0 || c.cooling_rate < 0.0 ||
            c.evaporation_per_second < 0.0 || c.fuel_extinguish < 0.0)
            return false;

        auto next_temp = temperature;
        auto next_burning = burning;
        for (std::size_t i = 0; i < kCells; ++i) {
            wetness[i] = std::max(0.0, wetness[i] - c.evaporation_per_second * dt);
            const double left = i == 0 ? temperature[i] : temperature[i - 1];
            const double right = i + 1 == kCells ? temperature[i] : temperature[i + 1];
            const double diffusion = c.diffusivity * (left + right - 2.0 * temperature[i]);
            const double combustion = burning[i]
                ? c.base_burn_rate + c.brew_heat_rate * c.brew_heat_scale * wetness[i]
                : 0.0;
            const double cooling = c.cooling_rate * (temperature[i] - c.ambient_c);
            next_temp[i] = std::max(c.ambient_c,
                temperature[i] + (diffusion + combustion - cooling) * dt);
            if (!burning[i] && next_temp[i] >= c.ignition_c &&
                wetness[i] > c.fuel_extinguish) next_burning[i] = true;
            if (burning[i] && wetness[i] <= c.fuel_extinguish) next_burning[i] = false;
        }
        temperature = next_temp;
        burning = next_burning;
        return true;
    }
};

struct Quarma {
    std::uint32_t total = 0;
    std::uint32_t saved = 0;
    std::uint32_t killed = 0;

    double score() const noexcept {
        if (total == 0 || saved > total || killed > total) return 0.0;
        const double raw = (static_cast<double>(saved) -
                            0.5 * static_cast<double>(killed)) /
                           static_cast<double>(total);
        return std::clamp(raw, 0.0, 1.0);
    }
    bool valid() const noexcept { return total > 0 && saved <= total && killed <= total; }
    bool good_ending(double threshold = 0.5) const noexcept {
        return valid() && std::isfinite(threshold) && threshold >= 0.0 &&
               threshold <= 1.0 && score() >= threshold;
    }
};

struct AbeState {
    double x_px = 0.0;
    double y_px = 0.0;
    double vy_px_s = 0.0;
    bool grounded = true;
    bool slig_awake = false;
    bool slig_possessed = false;
    double chant_radius_px = 0.0;
    MudokonEmotion emotion = MudokonEmotion::Normal;
};

struct MovementConfig {
    double grid_px = 25.0;
    double sneak_speed = 45.0;
    double walk_speed = 110.0;
    double run_speed = 230.0;
    double roll_speed = 260.0;
    double gravity = 820.0;
    double jump_impulse = 340.0;
    double chant_expand_speed = 140.0;
    double chant_max_radius = 180.0;
    double chant_contract_speed = 220.0;
    double slig_wake_threshold = 12.0;
};

class OddworldMechanics120Hz {
public:
    bool step_abe(AbeState& a, AbeMove move, double slig_x,
                  bool jump_pressed, bool jump_released,
                  bool apology, const MovementConfig& c = {},
                  double dt = kDt) const noexcept {
        if (!finite(a.x_px) || !finite(a.y_px) || !finite(a.vy_px_s) ||
            !finite(slig_x) || !finite(dt) || dt <= 0.0 ||
            !finite(c.grid_px) || c.grid_px <= 0.0 ||
            !finite(c.gravity) || c.gravity < 0.0 ||
            !finite(c.jump_impulse) || c.jump_impulse < 0.0)
            return false;

        double speed = 0.0, noise = 0.0;
        switch (move) {
            case AbeMove::Sneak: speed = c.sneak_speed; noise = 0.0; break;
            case AbeMove::Walk: speed = c.walk_speed; noise = 35.0; break;
            case AbeMove::Run: speed = c.run_speed; noise = 95.0; break;
            case AbeMove::Roll: speed = c.roll_speed; noise = 55.0; break;
            case AbeMove::Chant: speed = 0.0; noise = 15.0; break;
        }
        a.x_px += speed * dt;
        if (jump_pressed && a.grounded) {
            a.vy_px_s = c.jump_impulse;
            a.grounded = false;
        }
        if (!a.grounded) {
            a.vy_px_s -= c.gravity * dt;
            // Optional early-release velocity cut, supplied as a configurable
            // gameplay rule rather than a claim about every Oddworld title.
            if (jump_released && a.vy_px_s > 0.0) a.vy_px_s *= 0.5;
            a.y_px += a.vy_px_s * dt;
            if (a.y_px <= 0.0) {
                a.y_px = 0.0;
                a.vy_px_s = 0.0;
                a.grounded = true;
            }
        }

        const double distance_tiles = std::max(1.0, std::abs(slig_x - a.x_px) / c.grid_px);
        if (!a.slig_awake && noise / distance_tiles >= c.slig_wake_threshold)
            a.slig_awake = true;

        if (apology && (a.emotion == MudokonEmotion::Angry ||
                        a.emotion == MudokonEmotion::Depressed))
            a.emotion = MudokonEmotion::Normal;

        if (move == AbeMove::Chant) {
            a.chant_radius_px = std::min(c.chant_max_radius,
                                         a.chant_radius_px + c.chant_expand_speed * dt);
            if (!a.slig_possessed &&
                std::abs(slig_x - a.x_px) <= a.chant_radius_px)
                a.slig_possessed = true;
        } else {
            a.chant_radius_px = std::max(0.0,
                a.chant_radius_px - c.chant_contract_speed * dt);
        }
        return true;
    }

    static double snap_to_grid(double x_px, double grid_px = 25.0) noexcept {
        if (!finite(x_px) || !finite(grid_px) || grid_px <= 0.0) return 0.0;
        return std::round(x_px / grid_px) * grid_px;
    }

private:
    static bool finite(double x) noexcept { return std::isfinite(x); }
};

} // namespace mtb::oddworld

#ifndef MTB_ODDWORLD_NO_MAIN
int main() {
    using namespace mtb::oddworld;
    ThermalField fire;
    fire.reset();
    if (!fire.coat(4, 18)) return 1;
    fire.burning[4] = true;
    fire.temperature[4] = 350.0;
    int water = 2;
    ThermalConfig thermal{};
    for (int tick = 0; tick < 600; ++tick) {
        if (tick == 180) fire.extinguish(14, 2, water, thermal.ambient_c);
        if (!fire.step(thermal)) return 2;
    }

    AbeState abe{};
    abe.emotion = MudokonEmotion::Depressed;
    OddworldMechanics120Hz mechanics;
    for (int tick = 0; tick < 480; ++tick) {
        const auto mode = tick < 240 ? AbeMove::Sneak : AbeMove::Chant;
        if (!mechanics.step_abe(abe, mode, 320.0, false, false,
                                tick == 230)) return 3;
    }
    const Quarma q{299, 215, 12};
    if (!q.valid()) return 4;

    // Small deterministic assertions: grid snap, Quarma validation and thermal API.
    if (OddworldMechanics120Hz::snap_to_grid(37.5) != 50.0) return 5;
    if (!q.good_ending()) return 6;
    if (Quarma{0, 0, 0}.valid()) return 7;
    return 0;
}
#endif
