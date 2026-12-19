#pragma once

#include "stage_biome_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stop_token>

namespace mtb::stage {

struct CpuBiomeSettings {
    double default_temperature = 15.0;
    double default_moisture = 0.50;

    double beach_height = 2.0;
    double mountain_height = 1200.0;

    double freezing_temperature = -5.0;
    double tundra_temperature = 5.0;
    double tropical_temperature = 24.0;

    double desert_moisture = 0.20;
    double forest_moisture = 0.55;
    double jungle_moisture = 0.75;
    double wetland_moisture = 0.85;

    double maximum_wetland_slope = 0.05;
    double maximum_fertile_slope = 0.75;

    double fertility_multiplier = 1.0;
    double vegetation_multiplier = 1.0;

    bool enable_beaches = true;
    bool enable_mountains = true;
    bool enable_wetlands = true;
    bool enable_mangroves = true;

    [[nodiscard]] bool valid() const noexcept {
        const auto unit = [](double value) noexcept {
            return std::isfinite(value) &&
                   value >= 0.0 &&
                   value <= 1.0;
        };

        const auto multiplier =
            [](double value) noexcept {
                return std::isfinite(value) &&
                       value >= 0.0 &&
                       value <= 10.0;
            };

        return
            std::isfinite(default_temperature) &&
            default_temperature >= -273.15 &&
            default_temperature <= 1000.0 &&

            unit(default_moisture) &&

            std::isfinite(beach_height) &&
            beach_height >= 0.0 &&

            std::isfinite(mountain_height) &&
            mountain_height > beach_height &&

            std::isfinite(freezing_temperature) &&
            std::isfinite(tundra_temperature) &&
            std::isfinite(tropical_temperature) &&

            freezing_temperature <
                tundra_temperature &&

            tundra_temperature <
                tropical_temperature &&

            unit(desert_moisture) &&
            unit(forest_moisture) &&
            unit(jungle_moisture) &&
            unit(wetland_moisture) &&

            desert_moisture <= forest_moisture &&
            forest_moisture <= jungle_moisture &&
            jungle_moisture <= wetland_moisture &&

            unit(maximum_wetland_slope) &&

            std::isfinite(maximum_fertile_slope) &&
            maximum_fertile_slope > 0.0 &&

            multiplier(fertility_multiplier) &&
            multiplier(vegetation_multiplier);
    }
};

class CpuBiomeProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        16'777'216ULL;

    constexpr CpuBiomeProvider() = default;

    explicit constexpr CpuBiomeProvider(
        CpuBiomeSettings settings) noexcept
        : settings_(settings)
    {
    }

    // Configure only while generation is idle.
    [[nodiscard]] bool configure(
        CpuBiomeSettings settings) noexcept
    {
        if (!settings.valid()) {
            return false;
        }

        settings_ = settings;
        return true;
    }

    [[nodiscard]] constexpr const CpuBiomeSettings&
    settings() const noexcept
    {
        return settings_;
    }

    [[nodiscard]] bool generate(
        const BiomeGenerationRequest& request,
        std::span<BiomeCell> destination,
        std::stop_token stop = {}) const noexcept
    {
        if (stop.stop_requested() ||
            !settings_.valid() ||
            !valid_request(request, destination)) {
            return false;
        }

        if (!validate_inputs(request, stop)) {
            return false;
        }

        const bool climate_present =
            !request.climate_temperature.empty();

        const double water_level =
            static_cast<double>(request.water_level);

        for (std::uint32_t y = 0;
             y < request.height;
             ++y) {

            if (stop.stop_requested()) {
                return false;
            }

            const auto row =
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
                    row + static_cast<std::size_t>(x);

                const double elevation =
                    static_cast<double>(
                        request.terrain_heights[index]);

                const double temperature =
                    climate_present
                        ? static_cast<double>(
                            request.climate_temperature[
                                index])
                        : settings_.default_temperature;

                const double moisture =
                    climate_present
                        ? static_cast<double>(
                            request.climate_moisture[
                                index])
                        : settings_.default_moisture;

                const double relative_elevation =
                    elevation - water_level;

                const double slope =
                    relative_elevation > 0.0 &&
                    temperature >
                        settings_.freezing_temperature
                        ? terrain_slope(request, x, y)
                        : 0.0;

                const auto type =
                    classify(
                        relative_elevation,
                        temperature,
                        moisture,
                        slope);

                const double fertility =
                    calculate_fertility(
                        type,
                        temperature,
                        moisture,
                        slope);

                const double vegetation =
                    calculate_vegetation(
                        type,
                        fertility,
                        moisture,
                        request.seed,
                        x,
                        y);

                BiomeCell cell{};

                cell.type = type;

                cell.temperature =
                    static_cast<float>(temperature);

                cell.moisture =
                    static_cast<float>(moisture);

                cell.fertility =
                    static_cast<float>(fertility);

                cell.vegetation_density =
                    static_cast<float>(vegetation);

                if (!cell.valid()) {
                    return false;
                }

                destination[index] = cell;
            }
        }

        return !stop.stop_requested();
    }

private:
    [[nodiscard]] static bool valid_request(
        const BiomeGenerationRequest& request,
        std::span<const BiomeCell> destination) noexcept
    {
        if (request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U) {
            return false;
        }

        const auto cells =
            static_cast<std::uint64_t>(
                request.width) *
            static_cast<std::uint64_t>(
                request.height);

        if (cells > maximum_cells ||
            cells !=
                static_cast<std::uint64_t>(
                    destination.size()) ||
            cells !=
                static_cast<std::uint64_t>(
                    request.terrain_heights.size())) {
            return false;
        }

        const bool climate_present =
            !request.climate_temperature.empty() ||
            !request.climate_moisture.empty();

        if (climate_present &&
            (static_cast<std::uint64_t>(
                 request.climate_temperature.size()) !=
                 cells ||
             static_cast<std::uint64_t>(
                 request.climate_moisture.size()) !=
                 cells)) {
            return false;
        }

        return std::isfinite(request.cell_size) &&
               request.cell_size > 0.0f &&
               std::isfinite(request.water_level);
    }

    [[nodiscard]] static bool validate_inputs(
        const BiomeGenerationRequest& request,
        const std::stop_token& stop) noexcept
    {
        const bool climate_present =
            !request.climate_temperature.empty();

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

            if (climate_present) {
                const float temperature =
                    request.climate_temperature[i];

                const float moisture =
                    request.climate_moisture[i];

                if (!std::isfinite(temperature) ||
                    !std::isfinite(moisture) ||
                    moisture < 0.0f ||
                    moisture > 1.0f) {
                    return false;
                }
            }
        }

        return !stop.stop_requested();
    }

    [[nodiscard]] static double terrain_at(
        const BiomeGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        const auto index =
            static_cast<std::size_t>(y) *
            static_cast<std::size_t>(
                request.width) +
            static_cast<std::size_t>(x);

        return static_cast<double>(
            request.terrain_heights[index]);
    }

    [[nodiscard]] static double terrain_slope(
        const BiomeGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        const auto left =
            x > 0U ? x - 1U : x;

        const auto right =
            x + 1U < request.width
                ? x + 1U
                : x;

        const auto top =
            y > 0U ? y - 1U : y;

        const auto bottom =
            y + 1U < request.height
                ? y + 1U
                : y;

        const double dx =
            static_cast<double>(right - left) *
            static_cast<double>(request.cell_size);

        const double dy =
            static_cast<double>(bottom - top) *
            static_cast<double>(request.cell_size);

        const double gx =
            dx > 0.0
                ? (terrain_at(request, right, y) -
                   terrain_at(request, left, y)) / dx
                : 0.0;

        const double gy =
            dy > 0.0
                ? (terrain_at(request, x, bottom) -
                   terrain_at(request, x, top)) / dy
                : 0.0;

        return std::hypot(gx, gy);
    }

    [[nodiscard]] BiomeType classify(
        double relative_elevation,
        double temperature,
        double moisture,
        double slope) const noexcept
    {
        using enum BiomeType;

        if (relative_elevation <= 0.0) {
            return temperature <=
                       settings_.freezing_temperature
                ? Ice
                : Ocean;
        }

        if (temperature <=
            settings_.freezing_temperature) {
            return Ice;
        }

        if (settings_.enable_mangroves &&
            relative_elevation <=
                settings_.beach_height &&
            temperature >=
                settings_.tropical_temperature &&
            moisture >= settings_.jungle_moisture &&
            slope <= settings_.maximum_wetland_slope) {
            return Mangrove;
        }

        if (settings_.enable_beaches &&
            relative_elevation <=
                settings_.beach_height &&
            slope <= 0.25) {
            return Beach;
        }

        if (settings_.enable_mountains &&
            (relative_elevation >=
                 settings_.mountain_height ||
             slope >= 1.25)) {
            return Mountains;
        }

        if (temperature <=
            settings_.tundra_temperature) {
            return Tundra;
        }

        if (settings_.enable_wetlands &&
            moisture >= settings_.wetland_moisture &&
            slope <= settings_.maximum_wetland_slope) {
            return Wetlands;
        }

        if (moisture <= settings_.desert_moisture) {
            return Desert;
        }

        if (temperature >=
                settings_.tropical_temperature &&
            moisture >= settings_.jungle_moisture) {
            return Jungle;
        }

        if (moisture >= settings_.forest_moisture) {
            return Forest;
        }

        return Plains;
    }

    [[nodiscard]] static constexpr double
    base_fertility(BiomeType type) noexcept
    {
        using enum BiomeType;

        switch (type) {
            case Ocean:     return 0.00;
            case Beach:     return 0.10;
            case Plains:    return 0.80;
            case Forest:    return 0.85;
            case Jungle:    return 0.75;
            case Desert:    return 0.08;
            case Tundra:    return 0.20;
            case Ice:       return 0.00;
            case Mountains: return 0.15;
            case Wetlands:  return 0.90;
            case Mangrove:  return 0.75;
            case Volcanic:  return 0.45;
            case Farmland:  return 0.95;
            case Urban:     return 0.05;
            case Metallic:  return 0.00;
            case Glass:     return 0.00;
            case Lunar:     return 0.00;
            case Alien:     return 0.50;
            default:        return 0.00;
        }
    }

    [[nodiscard]] static constexpr double
    base_vegetation(BiomeType type) noexcept
    {
        using enum BiomeType;

        switch (type) {
            case Ocean:     return 0.00;
            case Beach:     return 0.05;
            case Plains:    return 0.65;
            case Forest:    return 0.85;
            case Jungle:    return 1.00;
            case Desert:    return 0.08;
            case Tundra:    return 0.15;
            case Ice:       return 0.00;
            case Mountains: return 0.15;
            case Wetlands:  return 0.80;
            case Mangrove:  return 0.90;
            case Volcanic:  return 0.10;
            case Farmland:  return 0.85;
            case Urban:     return 0.05;
            case Metallic:  return 0.00;
            case Glass:     return 0.00;
            case Lunar:     return 0.00;
            case Alien:     return 0.50;
            default:        return 0.00;
        }
    }

    [[nodiscard]] double calculate_fertility(
        BiomeType type,
        double temperature,
        double moisture,
        double slope) const noexcept
    {
        const double base =
            base_fertility(type);

        if (base == 0.0) {
            return 0.0;
        }

        const double temperature_factor =
            std::clamp(
                1.0 -
                std::abs(temperature - 20.0) / 60.0,
                0.0,
                1.0);

        const double moisture_factor =
            0.25 + moisture * 0.75;

        const double slope_factor =
            std::clamp(
                1.0 -
                slope /
                    settings_.maximum_fertile_slope,
                0.0,
                1.0);

        return std::clamp(
            base *
            temperature_factor *
            moisture_factor *
            slope_factor *
            settings_.fertility_multiplier,
            0.0,
            1.0);
    }

    [[nodiscard]] static constexpr double
    cell_random(
        std::uint64_t seed,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        const auto coordinates =
            (static_cast<std::uint64_t>(x) << 32U) |
            static_cast<std::uint64_t>(y);

        return static_cast<double>(
            random_unit(
                mix_seed(
                    seed ^
                    coordinates ^
                    0xB10B10ULL)));
    }

    [[nodiscard]] double calculate_vegetation(
        BiomeType type,
        double fertility,
        double moisture,
        std::uint64_t seed,
        std::uint32_t x,
        std::uint32_t y) const noexcept
    {
        const double base =
            base_vegetation(type);

        if (base == 0.0) {
            return 0.0;
        }

        const double variation =
            0.85 +
            cell_random(seed, x, y) * 0.30;

        const double fertility_factor =
            0.15 + fertility * 0.85;

        const double moisture_factor =
            0.20 + moisture * 0.80;

        return std::clamp(
            base *
            fertility_factor *
            moisture_factor *
            variation *
            settings_.vegetation_multiplier,
            0.0,
            1.0);
    }

    CpuBiomeSettings settings_{};
};

static_assert(BiomeProvider<CpuBiomeProvider>);

} // namespace mtb::stage
