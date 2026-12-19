#pragma once

#include "stage_climate_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <span>
#include <stop_token>

namespace mtb::stage {

class CpuClimateProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        16'777'216ULL;

    [[nodiscard]] bool generate(
        const ClimateGenerationRequest& request,
        std::span<float> temperature,
        std::span<float> moisture,
        std::stop_token stop = {}) const noexcept
    {
        if (stop.stop_requested() ||
            !valid_request(
                request,
                temperature,
                moisture)) {
            return false;
        }

        const auto prepared = prepare(request);
        if (!prepared.valid()) {
            return false;
        }

        // Validate all input elevations before mutating outputs
        // so invalid terrain data never leaves partial results.
        for (std::size_t i = 0;
             i < request.terrain_heights.size();
             ++i) {

            if ((i & 4095U) == 0U &&
                stop.stop_requested()) {
                return false;
            }

            if (!std::isfinite(
                    request.terrain_heights[i])) {
                return false;
            }
        }

        const double width_scale =
            request.width > 1U
                ? static_cast<double>(
                    request.width - 1U)
                : 1.0;

        const double height_scale =
            request.height > 1U
                ? static_cast<double>(
                    request.height - 1U)
                : 1.0;

        for (std::uint32_t y = 0;
             y < request.height;
             ++y) {

            if (stop.stop_requested()) {
                return false;
            }

            const double ny =
                static_cast<double>(y) /
                height_scale;

            const auto row_octaves =
                prepare_row_octaves(
                    ny,
                    prepared);

            const auto row_offset =
                static_cast<std::size_t>(y) *
                static_cast<std::size_t>(
                    request.width);

            for (std::uint32_t x = 0;
                 x < request.width;
                 ++x) {

                if (x > 0U &&
                    (x & 255U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                const auto index =
                    row_offset +
                    static_cast<std::size_t>(x);

                const double nx =
                    static_cast<double>(x) /
                    width_scale;

                const auto sample =
                    sample_climate(
                        nx,
                        row_octaves,
                        static_cast<double>(
                            request.terrain_heights[index]),
                        prepared);

                if (!std::isfinite(sample.temperature) ||
                    !std::isfinite(sample.moisture)) {
                    return false;
                }

                temperature[index] =
                    static_cast<float>(
                        sample.temperature);

                moisture[index] =
                    static_cast<float>(
                        sample.moisture);
            }
        }

        return !stop.stop_requested();
    }

private:
    struct ClimateSample {
        double temperature = 0.0;
        double moisture = 0.0;
    };

    struct PresetModifiers {
        double temperature_offset = 0.0;
        double moisture_offset = 0.0;

        double seasonal_multiplier = 1.0;
        double lapse_multiplier = 1.0;
        double latitude_multiplier = 1.0;

        double water_moisture = 0.15;
        double altitude_drying = 0.00003;
    };

    struct PreparedClimate {
        PresetModifiers modifiers{};

        double water_level = 0.0;

        double base_temperature = 0.0;
        double base_moisture = 0.0;
        double minimum_temperature = -100.0;
        double maximum_temperature = 100.0;

        double seasonal_temperature = 0.0;
        double latitude_cooling = 0.0;
        double lapse_rate = 0.0;

        double temperature_variation = 0.0;
        double moisture_variation = 0.0;

        std::uint64_t temperature_seed = 0;
        std::uint64_t moisture_seed = 0;
        std::uint64_t regional_seed = 0;

        bool is_lunar = false;

        [[nodiscard]] bool valid() const noexcept {
            return std::isfinite(water_level) &&
                   std::isfinite(base_temperature) &&
                   std::isfinite(base_moisture) &&
                   std::isfinite(minimum_temperature) &&
                   std::isfinite(maximum_temperature) &&
                   minimum_temperature <= maximum_temperature &&
                   std::isfinite(seasonal_temperature) &&
                   std::isfinite(latitude_cooling) &&
                   std::isfinite(lapse_rate) &&
                   std::isfinite(temperature_variation) &&
                   std::isfinite(moisture_variation);
        }
    };

    struct RowLatticeY {
        double ty = 0.0;
        std::uint64_t hy0 = 0;
        std::uint64_t hy1 = 0;
    };

    struct RowOctaves {
        RowLatticeY regional_x2{};
        RowLatticeY broad_x3{};
        RowLatticeY medium_x8{};
        RowLatticeY detail_x20{};
    };

    [[nodiscard]] static bool valid_request(
        const ClimateGenerationRequest& request,
        std::span<const float> temperature,
        std::span<const float> moisture) noexcept
    {
        if (request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U ||
            !request.climate.valid()) {
            return false;
        }

        const auto overlaps = [](std::span<const float> a,
                                 std::span<const float> b) noexcept {
            if (a.empty() || b.empty()) {
                return false;
            }
            const std::less<const float*> less{};
            return less(a.data(), b.data() + b.size()) &&
                   less(b.data(), a.data() + a.size());
        };

        if (overlaps(temperature, moisture) ||
            overlaps(temperature, request.terrain_heights) ||
            overlaps(moisture, request.terrain_heights)) {
            return false;
        }

        const auto cells =
            static_cast<std::uint64_t>(
                request.width) *
            static_cast<std::uint64_t>(
                request.height);

        return cells <= maximum_cells &&

               cells ==
                   static_cast<std::uint64_t>(
                       temperature.size()) &&

               cells ==
                   static_cast<std::uint64_t>(
                       moisture.size()) &&

               cells ==
                   static_cast<std::uint64_t>(
                       request.terrain_heights.size()) &&

               std::isfinite(request.cell_size) &&
               request.cell_size > 0.0f &&

               std::isfinite(request.water_level);
    }

    [[nodiscard]] static constexpr double
    interpolate(
        double a,
        double b,
        double t) noexcept
    {
        return a + (b - a) * t;
    }

    [[nodiscard]] static constexpr double
    smooth(double value) noexcept
    {
        return value * value *
               (3.0 - 2.0 * value);
    }

    [[nodiscard]] static constexpr std::uint64_t
    hash_y_coordinate(std::int64_t y) noexcept
    {
        return mix_seed(
            static_cast<std::uint64_t>(y) ^
            0xD1B54A32D192ED03ULL);
    }

    [[nodiscard]] static constexpr double
    lattice_value(
        std::uint64_t hx,
        std::uint64_t hy,
        std::uint64_t seed) noexcept
    {
        const auto hash =
            mix_seed(seed ^ hx ^ hy);

        constexpr double inverse =
            1.0 / 9'007'199'254'740'992.0;

        return
            static_cast<double>(hash >> 11U) *
            inverse;
    }

    [[nodiscard]] static RowLatticeY
    prepare_row_y(double y) noexcept
    {
        const double floor_y = std::floor(y);

        const auto iy =
            static_cast<std::int64_t>(floor_y);

        return {
            .ty = smooth(y - floor_y),
            .hy0 = hash_y_coordinate(iy),
            .hy1 = hash_y_coordinate(iy + 1)
        };
    }

    [[nodiscard]] static RowOctaves
    prepare_row_octaves(
        double ny,
        const PreparedClimate& prepared) noexcept
    {
        RowOctaves rows{};

        const bool need_regional =
            prepared.temperature_variation != 0.0 ||
            (!prepared.is_lunar &&
             prepared.moisture_variation != 0.0);

        if (need_regional) {
            rows.broad_x3 = prepare_row_y(ny * 3.0);
            rows.medium_x8 = prepare_row_y(ny * 8.0);
            rows.detail_x20 = prepare_row_y(ny * 20.0);
        }

        if (!prepared.is_lunar) {
            rows.regional_x2 = prepare_row_y(ny * 2.0);
        }

        return rows;
    }

    [[nodiscard]] static double value_noise(
        double x,
        const RowLatticeY& row_y,
        std::uint64_t seed) noexcept
    {
        const double floor_x = std::floor(x);

        const auto ix =
            static_cast<std::int64_t>(floor_x);

        const double tx =
            smooth(x - floor_x);

        const auto hx0 =
            mix_seed(static_cast<std::uint64_t>(ix));

        const auto hx1 =
            mix_seed(static_cast<std::uint64_t>(ix + 1));

        const double a =
            lattice_value(hx0, row_y.hy0, seed);

        const double b =
            lattice_value(hx1, row_y.hy0, seed);

        const double c =
            lattice_value(hx0, row_y.hy1, seed);

        const double d =
            lattice_value(hx1, row_y.hy1, seed);

        return interpolate(
            interpolate(a, b, tx),
            interpolate(c, d, tx),
            row_y.ty);
    }

    [[nodiscard]] static double regional_noise(
        double x,
        const RowOctaves& rows,
        std::uint64_t seed) noexcept
    {
        const double broad =
            value_noise(
                x * 3.0,
                rows.broad_x3,
                seed);

        const double medium =
            value_noise(
                x * 8.0,
                rows.medium_x8,
                seed ^ 0xA53CULL);

        const double detail =
            value_noise(
                x * 20.0,
                rows.detail_x20,
                seed ^ 0xB728ULL);

        return broad * 0.60 +
               medium * 0.30 +
               detail * 0.10;
    }

    [[nodiscard]] static constexpr PresetModifiers
    preset_modifiers(
        ClimatePreset preset) noexcept
    {
        using enum ClimatePreset;

        PresetModifiers result{};

        switch (preset) {
            case Temperate:
            case Custom:
            case Count:
                break;

            case Tropical:
                result.temperature_offset = 12.0;
                result.moisture_offset = 0.30;
                result.seasonal_multiplier = 0.25;
                result.water_moisture = 0.20;
                break;

            case Desert:
                result.temperature_offset = 15.0;
                result.moisture_offset = -0.40;
                result.seasonal_multiplier = 0.65;
                result.water_moisture = 0.05;
                result.altitude_drying = 0.00006;
                break;

            case Arctic:
                result.temperature_offset = -35.0;
                result.moisture_offset = -0.20;
                result.seasonal_multiplier = 1.4;
                result.water_moisture = 0.05;
                break;

            case Alpine:
                result.temperature_offset = -8.0;
                result.lapse_multiplier = 1.2;
                result.moisture_offset = 0.10;
                break;

            case Mediterranean:
                result.temperature_offset = 5.0;
                result.moisture_offset = -0.10;
                result.seasonal_multiplier = 0.8;
                break;

            case Continental:
                result.temperature_offset = -2.0;
                result.seasonal_multiplier = 1.5;
                result.moisture_offset = -0.05;
                break;

            case Oceanic:
                result.moisture_offset = 0.25;
                result.seasonal_multiplier = 0.5;
                result.water_moisture = 0.30;
                break;

            case Volcanic:
                result.temperature_offset = 20.0;
                result.moisture_offset = -0.15;
                result.lapse_multiplier = 0.5;
                break;

            case Lunar:
                result.temperature_offset = -30.0;
                result.moisture_offset = -1.0;
                result.seasonal_multiplier = 0.0;
                result.lapse_multiplier = 0.0;
                result.latitude_multiplier = 0.0;
                result.water_moisture = 0.0;
                result.altitude_drying = 0.0;
                break;

            case Alien:
                result.temperature_offset = 8.0;
                result.moisture_offset = 0.15;
                result.seasonal_multiplier = 1.25;
                result.lapse_multiplier = 0.75;
                break;
        }

        return result;
    }

    [[nodiscard]] static PreparedClimate prepare(
        const ClimateGenerationRequest& request) noexcept
    {
        PreparedClimate result{};

        result.modifiers =
            preset_modifiers(
                request.climate.preset);

        result.is_lunar =
            request.climate.preset ==
            ClimatePreset::Lunar;

        result.water_level =
            static_cast<double>(
                request.water_level);

        result.base_temperature =
            static_cast<double>(
                request.climate.base_temperature) +
            result.modifiers.temperature_offset;

        result.base_moisture =
            static_cast<double>(
                request.climate.base_moisture) +
            result.modifiers.moisture_offset;

        result.minimum_temperature =
            static_cast<double>(
                request.climate.minimum_temperature);

        result.maximum_temperature =
            static_cast<double>(
                request.climate.maximum_temperature);

        constexpr double two_pi =
            2.0 * std::numbers::pi_v<double>;

        const double phase =
            static_cast<double>(
                request.climate.seasonal_phase);

        const double hemisphere =
            request.climate.latitude_degrees < 0.0f
                ? -1.0
                : 1.0;

        result.seasonal_temperature =
            std::cos(phase * two_pi) *
            hemisphere *
            static_cast<double>(
                request.climate.seasonal_amplitude) *
            result.modifiers.seasonal_multiplier;

        const double latitude =
            std::abs(
                static_cast<double>(
                    request.climate.latitude_degrees));

        const double latitude_ratio =
            latitude / 90.0;

        result.latitude_cooling =
            latitude_ratio *
            latitude_ratio *
            25.0 *
            result.modifiers.latitude_multiplier;

        result.lapse_rate =
            static_cast<double>(
                request.climate.altitude_lapse_rate) *
            result.modifiers.lapse_multiplier;

        result.temperature_variation =
            static_cast<double>(
                request.climate.temperature_variation);

        result.moisture_variation =
            static_cast<double>(
                request.climate.moisture_variation);

        result.temperature_seed =
            mix_seed(
                request.seed ^
                0xF1357AEA2E62A9C5ULL);

        result.moisture_seed =
            mix_seed(
                request.seed ^
                0xC6BC279692B5CC83ULL);

        result.regional_seed =
            mix_seed(
                request.seed ^
                0x9E3779B97F4A7C15ULL);

        return result;
    }

    [[nodiscard]] static ClimateSample
    sample_climate(
        double x,
        const RowOctaves& rows,
        double elevation,
        const PreparedClimate& prepared) noexcept
    {
        const auto& modifiers =
            prepared.modifiers;

        const double relative_elevation =
            elevation - prepared.water_level;

        const double altitude =
            (std::max)(
                0.0,
                relative_elevation);

        const double temperature_noise =
            prepared.temperature_variation != 0.0
                ? regional_noise(
                      x,
                      rows,
                      prepared.temperature_seed) *
                      2.0 - 1.0
                : 0.0;

        double temperature =
            prepared.base_temperature +
            prepared.seasonal_temperature -
            prepared.latitude_cooling -
            altitude * prepared.lapse_rate +
            temperature_noise *
                prepared.temperature_variation;

        if (relative_elevation <= 0.0) {
            temperature = interpolate(
                temperature,
                prepared.base_temperature,
                0.15);
        }

        temperature = std::clamp(
            temperature,
            prepared.minimum_temperature,
            prepared.maximum_temperature);

        double moisture = 0.0;

        if (!prepared.is_lunar) {
            const double moisture_noise =
                prepared.moisture_variation != 0.0
                    ? regional_noise(
                          x,
                          rows,
                          prepared.moisture_seed) *
                          2.0 - 1.0
                    : 0.0;

            const double regional =
                value_noise(
                    x * 2.0,
                    rows.regional_x2,
                    prepared.regional_seed);

            moisture =
                prepared.base_moisture +
                moisture_noise *
                    prepared.moisture_variation;

            // Approximate maritime influence.
            // Not a distance-to-coast simulation.
            if (relative_elevation <= 0.0) {
                moisture += modifiers.water_moisture;
            }
            else if (modifiers.water_moisture != 0.0) {
                const double coastal_factor =
                    std::exp(
                        -relative_elevation / 100.0);

                moisture +=
                    coastal_factor *
                    modifiers.water_moisture;
            }

            // Approximate high-altitude drying.
            moisture -=
                altitude *
                modifiers.altitude_drying;

            // Regional variation in humidity.
            moisture +=
                (regional - 0.5) * 0.10;

            moisture = std::clamp(
                moisture,
                0.0,
                1.0);
        }

        return {
            .temperature = temperature,
            .moisture = moisture
        };
    }
};

static_assert(ClimateProvider<CpuClimateProvider>);

} // namespace mtb::stage
