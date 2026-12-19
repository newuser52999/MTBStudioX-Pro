#pragma once

#include "stage_water_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stop_token>

namespace mtb::stage {

struct CpuWaterSettings {
    double lake_depth = 3.0;
    double river_depth = 1.5;
    double stream_depth = 0.35;
    double wetland_depth = 0.20;

    double minimum_river_moisture = 0.65;
    double minimum_wetland_moisture = 0.80;

    double maximum_lake_slope = 0.025;
    double maximum_wetland_slope = 0.035;

    double river_probability = 0.08;
    double lake_probability = 0.15;

    double gravity = 9.81;
    double flow_multiplier = 0.75;

    double ocean_salinity = 0.035;
    double freshwater_salinity = 0.0005;

    double freezing_temperature = 0.0;
    double default_temperature = 15.0;
    double default_moisture = 0.50;

    bool enable_streams = true;
    bool enable_freezing = true;

    [[nodiscard]] bool valid() const noexcept {
        const auto positive = [](double value) noexcept {
            return std::isfinite(value) &&
                   value > 0.0;
        };

        const auto unit = [](double value) noexcept {
            return std::isfinite(value) &&
                   value >= 0.0 &&
                   value <= 1.0;
        };

        return positive(lake_depth) &&
               positive(river_depth) &&
               positive(stream_depth) &&
               positive(wetland_depth) &&

               unit(minimum_river_moisture) &&
               unit(minimum_wetland_moisture) &&

               unit(maximum_lake_slope) &&
               unit(maximum_wetland_slope) &&

               unit(river_probability) &&
               unit(lake_probability) &&

               positive(gravity) &&
               gravity <= 100.0 &&

               std::isfinite(flow_multiplier) &&
               flow_multiplier >= 0.0 &&
               flow_multiplier <= 10.0 &&

               unit(ocean_salinity) &&
               unit(freshwater_salinity) &&

               std::isfinite(freezing_temperature) &&
               std::isfinite(default_temperature) &&
               unit(default_moisture);
    }
};

class CpuWaterProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        4'194'304ULL;

    CpuWaterProvider() = default;

    explicit CpuWaterProvider(
        CpuWaterSettings settings) noexcept
        : settings_(settings)
    {
    }

    bool configure(
        CpuWaterSettings settings) noexcept
    {
        if (!settings.valid()) {
            return false;
        }
        settings_ = settings;
        return true;
    }

    [[nodiscard]] const CpuWaterSettings&
    settings() const noexcept
    {
        return settings_;
    }

    [[nodiscard]] bool generate(
        const WaterGenerationRequest& request,
        std::span<WaterCell> destination,
        std::stop_token stop = {}) const noexcept
    {
        if (stop.stop_requested() ||
            !settings_.valid() ||
            !valid_request(request, destination)) {
            return false;
        }

        constexpr double float_max =
            static_cast<double>(
                (std::numeric_limits<float>::max)());

        if (request.climate_temperature.empty() &&
            std::abs(settings_.default_temperature) >
                float_max) {
            return false;
        }

        if (!validate_inputs(request, stop)) {
            return false;
        }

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

                WaterCell cell{};

                if (!generate_cell(
                        request,
                        x,
                        y,
                        index,
                        cell)) {
                    return false;
                }

                if (!cell.valid(request.water)) {
                    return false;
                }

                destination[index] = cell;
            }
        }

        return !stop.stop_requested();
    }

private:
    struct TerrainGradient {
        double x = 0.0;
        double y = 0.0;
        double slope = 0.0;
    };

    [[nodiscard]] static bool valid_request(
        const WaterGenerationRequest& request,
        std::span<const WaterCell> destination) noexcept
    {
        if (request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U ||
            !request.water.valid()) {
            return false;
        }

        const auto cells =
            static_cast<std::uint64_t>(
                request.width) *
            static_cast<std::uint64_t>(
                request.height);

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

        return cells <= maximum_cells &&

               cells ==
                   static_cast<std::uint64_t>(
                       destination.size()) &&

               cells ==
                   static_cast<std::uint64_t>(
                       request.terrain_heights.size()) &&

               std::isfinite(request.cell_size) &&
               request.cell_size > 0.0f &&

               std::isfinite(request.water_level);
    }

    [[nodiscard]] static bool validate_inputs(
        const WaterGenerationRequest& request,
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
        const WaterGenerationRequest& request,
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

    [[nodiscard]] static TerrainGradient
    terrain_gradient(
        const WaterGenerationRequest& request,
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

        TerrainGradient result{};

        if (dx > 0.0) {
            result.x =
                (terrain_at(request, right, y) -
                 terrain_at(request, left, y)) / dx;
        }

        if (dy > 0.0) {
            result.y =
                (terrain_at(request, x, bottom) -
                 terrain_at(request, x, top)) / dy;
        }

        result.slope =
            std::hypot(result.x, result.y);

        return result;
    }

    [[nodiscard]] static bool local_depression(
        const WaterGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y,
        double elevation) noexcept
    {
        bool higher_neighbour = false;

        const auto min_x =
            x > 0U ? x - 1U : x;

        const auto max_x =
            x + 1U < request.width ? x + 1U : x;

        const auto min_y =
            y > 0U ? y - 1U : y;

        const auto max_y =
            y + 1U < request.height ? y + 1U : y;

        for (auto ny = min_y; ny <= max_y; ++ny) {
            for (auto nx = min_x; nx <= max_x; ++nx) {
                if (nx == x && ny == y) {
                    continue;
                }

                const double neighbour =
                    terrain_at(request, nx, ny);

                if (neighbour < elevation) {
                    return false;
                }

                higher_neighbour =
                    higher_neighbour ||
                    neighbour > elevation;
            }
        }

        return higher_neighbour;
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
                mix_seed(seed ^ coordinates)));
    }

    [[nodiscard]] bool generate_cell(
        const WaterGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y,
        std::size_t index,
        WaterCell& output) const noexcept
    {
        using enum WaterType;

        const double elevation =
            static_cast<double>(
                request.terrain_heights[index]);

        const double temperature =
            request.climate_temperature.empty()
                ? settings_.default_temperature
                : static_cast<double>(
                    request.climate_temperature[index]);

        const double moisture =
            request.climate_moisture.empty()
                ? settings_.default_moisture
                : static_cast<double>(
                    request.climate_moisture[index]);

        WaterType type = Dry;

        double depth = 0.0;
        double salinity = 0.0;

        TerrainGradient gradient{};

        const double sea_depth =
            static_cast<double>(
                request.water_level) - elevation;

        if (request.water.enable_oceans &&
            sea_depth > 0.0) {

            type = Ocean;
            depth = sea_depth;
            salinity = settings_.ocean_salinity;
        }
        else {
            const bool can_lake =
                request.water.enable_lakes &&
                moisture >= 0.55;

            const bool can_wetland =
                request.water.enable_wetlands &&
                moisture >=
                    settings_.minimum_wetland_moisture;

            const bool can_river =
                request.water.enable_rivers &&
                moisture >=
                    settings_.minimum_river_moisture;

            if (can_lake || can_wetland || can_river) {
                gradient =
                    terrain_gradient(request, x, y);

                if (can_lake &&
                    gradient.slope <=
                        settings_.maximum_lake_slope &&
                    cell_random(request.seed, x, y) <
                        settings_.lake_probability &&
                    local_depression(
                        request, x, y, elevation)) {

                    type = Lake;
                    depth = settings_.lake_depth;
                    salinity =
                        settings_.freshwater_salinity;
                }
                else if (
                    can_wetland &&
                    gradient.slope <=
                        settings_.maximum_wetland_slope) {

                    type = Wetland;
                    depth = settings_.wetland_depth;
                    salinity =
                        settings_.freshwater_salinity;
                }
                else if (
                    can_river &&
                    gradient.slope > 0.005) {

                    const double random =
                        cell_random(request.seed, x, y);

                    if (random <
                        settings_.river_probability) {

                        if (settings_.enable_streams &&
                            random <
                                settings_.river_probability *
                                    0.5) {

                            type = Stream;
                            depth = settings_.stream_depth;
                        }
                        else {
                            type = River;
                            depth = settings_.river_depth;
                        }

                        salinity =
                            settings_.freshwater_salinity;
                    }
                }
            }
        }

        depth = std::clamp(
            depth,
            0.0,
            static_cast<double>(
                request.water.maximum_depth));

        if (static_cast<float>(depth) <= 0.0f) {
            type = Dry;
            depth = 0.0;
            salinity = 0.0;
        }

        if (type != Dry &&
            request.water.enable_ice &&
            settings_.enable_freezing) {

            // Approximate saltwater freezing-point reduction.
            const double freezing_point =
                settings_.freezing_temperature -
                salinity * 54.0;

            if (temperature <= freezing_point) {
                type = Ice;
            }
        }

        double flow_x = 0.0;
        double flow_y = 0.0;

        if ((type == River || type == Stream) &&
            gradient.slope > 0.0) {

            const double slope_factor =
                std::clamp(
                    gradient.slope,
                    0.0,
                    1.0);

            double speed =
                std::sqrt(
                    settings_.gravity *
                    depth *
                    slope_factor) *
                settings_.flow_multiplier;

            speed = std::clamp(
                speed,
                0.0,
                static_cast<double>(
                    request.water.maximum_flow_speed));

            flow_x =
                -gradient.x /
                gradient.slope * speed;

            flow_y =
                -gradient.y /
                gradient.slope * speed;
        }

        constexpr double float_max =
            static_cast<double>(
                (std::numeric_limits<float>::max)());

        const double surface =
            elevation + depth;

        if (!std::isfinite(surface) ||
            std::abs(surface) > float_max ||
            std::abs(temperature) > float_max ||
            !std::isfinite(flow_x) ||
            !std::isfinite(flow_y)) {
            return false;
        }

        output.type = type;
        output.depth = static_cast<float>(depth);

        output.surface_height =
            static_cast<float>(surface);

        output.flow_x =
            static_cast<float>(flow_x);

        output.flow_y =
            static_cast<float>(flow_y);

        output.temperature =
            static_cast<float>(temperature);

        output.salinity =
            static_cast<float>(salinity);

        // Correct possible floating-point rounding
        // above the configured maximum flow speed.

        const double actual_speed =
            std::hypot(
                static_cast<double>(output.flow_x),
                static_cast<double>(output.flow_y));

        const double maximum_speed =
            static_cast<double>(
                request.water.maximum_flow_speed);

        if (actual_speed > maximum_speed &&
            actual_speed > 0.0) {

            const double correction =
                maximum_speed / actual_speed *
                0.999999;

            output.flow_x = static_cast<float>(
                static_cast<double>(output.flow_x) *
                correction);

            output.flow_y = static_cast<float>(
                static_cast<double>(output.flow_y) *
                correction);
        }

        return true;
    }

    CpuWaterSettings settings_{};
};

static_assert(WaterProvider<CpuWaterProvider>);

} // namespace mtb::stage
