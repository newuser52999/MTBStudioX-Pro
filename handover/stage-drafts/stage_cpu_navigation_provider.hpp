#pragma once

#include "stage_navigation_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <stop_token>
#include <vector>

namespace mtb::stage {

struct CpuNavigationSettings {
    float ground_cost = 1.0f;
    float road_cost = 0.65f;
    float bridge_cost = 0.85f;
    float shallow_water_cost = 2.0f;
    float deep_water_cost = 4.0f;
    float ice_cost = 2.5f;
    float mud_cost = 3.0f;

    float slope_cost_multiplier = 2.0f;

    bool rasterize_structures = true;
    bool enforce_agent_clearance = true;

    [[nodiscard]] bool valid() const noexcept {
        const auto cost = [](float value) noexcept {
            return std::isfinite(value) &&
                   value > 0.0f &&
                   value <= 1000.0f;
        };

        return cost(ground_cost) &&
               cost(road_cost) &&
               cost(bridge_cost) &&
               cost(shallow_water_cost) &&
               cost(deep_water_cost) &&
               cost(ice_cost) &&
               cost(mud_cost) &&
               std::isfinite(slope_cost_multiplier) &&
               slope_cost_multiplier >= 0.0f &&
               slope_cost_multiplier <= 100.0f;
    }
};

class CpuNavigationProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        4'194'304ULL;

    constexpr CpuNavigationProvider() = default;

    explicit constexpr CpuNavigationProvider(
        CpuNavigationSettings settings) noexcept
        : settings_(settings)
    {
    }

    // Configure only while generation is idle.
    [[nodiscard]] bool configure(
        CpuNavigationSettings settings) noexcept
    {
        if (!settings.valid()) {
            return false;
        }

        settings_ = settings;
        return true;
    }

    [[nodiscard]] constexpr const CpuNavigationSettings&
    settings() const noexcept
    {
        return settings_;
    }

    [[nodiscard]] bool generate(
        const NavigationGenerationRequest& request,
        std::span<NavigationCell> destination,
        std::stop_token stop = {}) const
    {
        if (stop.stop_requested() ||
            !settings_.valid() ||
            !valid_request(request, destination)) {
            return false;
        }

        if (!validate_inputs(request, stop)) {
            return false;
        }

        const auto count =
            request.terrain_heights.size();

        std::vector<NavigationCell> pending(count);

        for (std::uint32_t y = 0;
             y < request.height;
             ++y) {

            if (stop.stop_requested()) {
                return false;
            }

            for (std::uint32_t x = 0;
                 x < request.width;
                 ++x) {

                if (x > 0U &&
                    (x & 255U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                const auto index =
                    cell_index(request, x, y);

                pending[index] =
                    classify_cell(request, x, y);
            }
        }

        if (settings_.rasterize_structures &&
            !rasterize_structures(
                request, pending, stop)) {
            return false;
        }

        if (settings_.enforce_agent_clearance &&
            !apply_clearance(
                request, pending, stop)) {
            return false;
        }

        if (!assign_regions(
                request, pending, stop)) {
            return false;
        }

        for (std::size_t i = 0;
             i < pending.size();
             ++i) {

            if ((i & 4095U) == 0U &&
                stop.stop_requested()) {
                return false;
            }

            if (!pending[i].valid(
                    request.navigation)) {
                return false;
            }
        }

        if (stop.stop_requested()) {
            return false;
        }

        std::ranges::copy(
            pending,
            destination.begin());

        return true;
    }

private:
    [[nodiscard]] static bool valid_request(
        const NavigationGenerationRequest& request,
        std::span<const NavigationCell> destination)
        noexcept
    {
        if (request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U ||
            !request.navigation.valid() ||
            !std::isfinite(request.cell_size) ||
            request.cell_size <= 0.0f) {
            return false;
        }

        const auto cells =
            static_cast<std::uint64_t>(
                request.width) *
            static_cast<std::uint64_t>(
                request.height);

        return cells <= maximum_cells &&

               cells == static_cast<std::uint64_t>(
                   request.terrain_heights.size()) &&

               cells == static_cast<std::uint64_t>(
                   destination.size()) &&

               (request.water.empty() ||
                cells == static_cast<std::uint64_t>(
                    request.water.size()));
    }

    [[nodiscard]] static bool validate_inputs(
        const NavigationGenerationRequest& request,
        const std::stop_token& stop) noexcept
    {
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

            if (!request.water.empty()) {
                const auto& water =
                    request.water[i];

                if (!std::isfinite(water.depth) ||
                    water.depth < 0.0f ||
                    !std::isfinite(
                        water.surface_height) ||
                    static_cast<std::uint8_t>(water.type) >=
                        static_cast<std::uint8_t>(
                            WaterType::Count)) {
                    return false;
                }
            }
        }

        std::size_t checked = 0;

        for (const auto& structure :
             request.structures) {

            if ((checked++ & 255U) == 0U &&
                stop.stop_requested()) {
                return false;
            }

            if (structure.cell_x >= request.width ||
                structure.cell_y >= request.height ||
                !std::isfinite(structure.width) ||
                structure.width <= 0.0f ||
                !std::isfinite(structure.length) ||
                structure.length <= 0.0f ||
                !std::isfinite(structure.height) ||
                structure.height <= 0.0f ||
                !structure.asset.valid() ||
                static_cast<std::uint8_t>(structure.type) >=
                    static_cast<std::uint8_t>(
                        StructureType::Count)) {
                return false;
            }
        }

        return !stop.stop_requested();
    }

    [[nodiscard]] static std::size_t cell_index(
        const NavigationGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        return static_cast<std::size_t>(y) *
                   static_cast<std::size_t>(
                       request.width) +
               static_cast<std::size_t>(x);
    }

    [[nodiscard]] static double elevation(
        const NavigationGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        return static_cast<double>(
            request.terrain_heights[
                cell_index(request, x, y)]);
    }

    [[nodiscard]] static double terrain_slope(
        const NavigationGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        const auto left =
            x > 0U ? x - 1U : x;

        const auto right =
            x + 1U < request.width ? x + 1U : x;

        const auto top =
            y > 0U ? y - 1U : y;

        const auto bottom =
            y + 1U < request.height ? y + 1U : y;

        const double cell =
            static_cast<double>(request.cell_size);

        const double dx =
            static_cast<double>(right - left) * cell;

        const double dy =
            static_cast<double>(bottom - top) * cell;

        const double gx =
            dx > 0.0
                ? (elevation(request, right, y) -
                   elevation(request, left, y)) / dx
                : 0.0;

        const double gy =
            dy > 0.0
                ? (elevation(request, x, bottom) -
                   elevation(request, x, top)) / dy
                : 0.0;

        return std::atan(std::hypot(gx, gy)) *
               180.0 / std::numbers::pi_v<double>;
    }

    static void block(
        NavigationCell& cell) noexcept
    {
        cell.area = NavigationArea::Blocked;
        cell.traversable = false;
        cell.clearance_radius = 0.0f;
        cell.clearance_height = 0.0f;
        cell.movement_cost = 0.0f;
        cell.region_id = 0U;
    }

    static void make_traversable(
        NavigationCell& cell,
        NavigationArea area,
        float cost,
        const NavigationSettings& navigation)
        noexcept
    {
        cell.area = area;
        cell.traversable = true;

        cell.clearance_radius =
            navigation.agent_radius;

        cell.clearance_height =
            navigation.agent_height;

        cell.movement_cost =
            (std::min)(
                cost,
                navigation.maximum_movement_cost);

        // Replaced during connected-region generation.
        cell.region_id = 1U;
    }

    [[nodiscard]] NavigationCell classify_cell(
        const NavigationGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) const noexcept
    {
        using A = NavigationArea;

        const auto index =
            cell_index(request, x, y);

        const auto& navigation =
            request.navigation;

        NavigationCell cell{};

        cell.elevation =
            request.terrain_heights[index];

        cell.slope_degrees =
            static_cast<float>(
                terrain_slope(request, x, y));

        block(cell);

        if (cell.slope_degrees >
            navigation.maximum_slope_degrees) {
            return cell;
        }

        A area = A::Ground;
        float cost = settings_.ground_cost;

        if (!request.water.empty() &&
            request.water[index].depth > 0.0f) {

            const auto& water =
                request.water[index];

            if (water.type == WaterType::Ice) {
                if (!navigation.allow_walking) {
                    return cell;
                }

                area = A::Ice;
                cost = settings_.ice_cost;
                cell.elevation = water.surface_height;

            } else if (
                navigation.allow_walking &&
                navigation.allow_wading &&
                water.depth <=
                    navigation.maximum_wading_depth) {

                area = A::ShallowWater;
                cost = settings_.shallow_water_cost;

            } else if (
                navigation.allow_swimming) {

                area = A::DeepWater;
                cost = settings_.deep_water_cost;
                cell.elevation = water.surface_height;

            } else {
                return cell;
            }

        } else if (!navigation.allow_walking) {
            return cell;
        }

        const float slope_factor =
            1.0f +
            (cell.slope_degrees / 90.0f) *
                settings_.slope_cost_multiplier;

        make_traversable(
            cell,
            area,
            cost * slope_factor,
            navigation);

        return cell;
    }

    [[nodiscard]] bool rasterize_structures(
        const NavigationGenerationRequest& request,
        std::vector<NavigationCell>& cells,
        const std::stop_token& stop) const noexcept
    {
        using S = StructureType;
        using A = NavigationArea;

        if (request.structures.empty()) {
            return !stop.stop_requested();
        }

        const double size =
            static_cast<double>(request.cell_size);

        const double width_d =
            static_cast<double>(request.width);

        const double height_d =
            static_cast<double>(request.height);

        // Walkable surfaces first, obstacles second.
        // This prevents a road from reopening a building.
        for (unsigned pass = 0; pass < 2U; ++pass) {

            std::size_t checked = 0;

            for (const auto& structure :
                 request.structures) {

                if ((checked++ & 255U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                const bool road =
                    structure.type == S::Road;

                const bool elevated =
                    structure.type == S::Bridge ||
                    structure.type == S::Platform;

                const bool walkable =
                    road || elevated;

                if ((pass == 0U) != walkable) {
                    continue;
                }

                const double cx =
                    (static_cast<double>(
                        structure.cell_x) + 0.5) *
                    size;

                const double cy =
                    (static_cast<double>(
                        structure.cell_y) + 0.5) *
                    size;

                const double half_width =
                    static_cast<double>(
                        structure.width) * 0.5;

                const double half_length =
                    static_cast<double>(
                        structure.length) * 0.5;

                const auto x0 =
                    static_cast<std::uint32_t>(
                        std::clamp(
                            std::floor(
                                (cx - half_width) /
                                size),
                            0.0,
                            width_d));

                const auto x1 =
                    static_cast<std::uint32_t>(
                        std::clamp(
                            std::ceil(
                                (cx + half_width) /
                                size),
                            0.0,
                            width_d));

                const auto y0 =
                    static_cast<std::uint32_t>(
                        std::clamp(
                            std::floor(
                                (cy - half_length) /
                                size),
                            0.0,
                            height_d));

                const auto y1 =
                    static_cast<std::uint32_t>(
                        std::clamp(
                            std::ceil(
                                (cy + half_length) /
                                size),
                            0.0,
                            height_d));

                for (auto y = y0; y < y1; ++y) {

                    if (stop.stop_requested()) {
                        return false;
                    }

                    for (auto x = x0; x < x1; ++x) {

                        if (x > x0 &&
                            (x & 255U) == 0U &&
                            stop.stop_requested()) {
                            return false;
                        }

                        auto& cell =
                            cells[
                                cell_index(
                                    request, x, y)];

                        if (!walkable) {
                            block(cell);
                            continue;
                        }

                        if (!request.navigation
                                 .allow_walking) {
                            continue;
                        }

                        if (road) {
                            if (cell.traversable &&
                                cell.area == A::Ground) {

                                make_traversable(
                                    cell,
                                    A::Road,
                                    settings_.road_cost,
                                    request.navigation);
                            }

                            continue;
                        }

                        cell.elevation =
                            structure.asset.position_y;

                        cell.slope_degrees = 0.0f;

                        make_traversable(
                            cell,
                            A::Bridge,
                            settings_.bridge_cost,
                            request.navigation);
                    }
                }
            }
        }

        return !stop.stop_requested();
    }

    [[nodiscard]] static bool apply_clearance(
        const NavigationGenerationRequest& request,
        std::vector<NavigationCell>& cells,
        const std::stop_token& stop)
    {
        const double radius =
            static_cast<double>(
                request.navigation.agent_radius);

        const double size =
            static_cast<double>(
                request.cell_size);

        const double padding =
            std::ceil(
                (std::max)(
                    0.0,
                    radius / size - 0.5));

        if (padding <= 0.0) {
            return !stop.stop_requested();
        }

        const auto min_dimension =
            static_cast<std::uint64_t>(
                (std::min)(
                    request.width,
                    request.height));

        if (padding >
                static_cast<double>(
                    (std::max)(
                        request.width,
                        request.height)) ||
            static_cast<std::uint64_t>(padding) * 2ULL >=
                min_dimension) {

            for (auto& cell : cells) {
                block(cell);
            }

            return !stop.stop_requested();
        }

        // Conservative square clearance using a
        // summed-area obstacle table.
        const auto stride =
            static_cast<std::size_t>(
                request.width) + 1U;

        const auto rows =
            static_cast<std::size_t>(
                request.height) + 1U;

        std::vector<std::uint32_t> obstacles(
            stride * rows, 0U);

        for (std::uint32_t y = 0;
             y < request.height;
             ++y) {

            if (stop.stop_requested()) {
                return false;
            }

            std::uint32_t row_sum = 0U;

            for (std::uint32_t x = 0;
                 x < request.width;
                 ++x) {

                if (x > 0U &&
                    (x & 255U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                const auto index =
                    cell_index(request, x, y);

                row_sum +=
                    cells[index].traversable
                        ? 0U : 1U;

                const auto offset =
                    (static_cast<std::size_t>(y) + 1U) *
                        stride +
                    static_cast<std::size_t>(x) + 1U;

                obstacles[offset] =
                    obstacles[offset - stride] +
                    row_sum;
            }
        }

        const auto pad =
            static_cast<std::uint32_t>(padding);

        for (std::uint32_t y = 0;
             y < request.height;
             ++y) {

            if (stop.stop_requested()) {
                return false;
            }

            for (std::uint32_t x = 0;
                 x < request.width;
                 ++x) {

                if (x > 0U &&
                    (x & 255U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                auto& cell =
                    cells[cell_index(request, x, y)];

                if (!cell.traversable) {
                    continue;
                }

                if (x < pad ||
                    y < pad ||
                    x + pad >= request.width ||
                    y + pad >= request.height) {

                    block(cell);
                    continue;
                }

                const auto left =
                    static_cast<std::size_t>(x - pad);

                const auto top =
                    static_cast<std::size_t>(y - pad);

                const auto right =
                    static_cast<std::size_t>(
                        x + pad + 1U);

                const auto bottom =
                    static_cast<std::size_t>(
                        y + pad + 1U);

                const auto count =
                    static_cast<std::int64_t>(
                        obstacles[bottom * stride + right]) -
                    static_cast<std::int64_t>(
                        obstacles[top * stride + right]) -
                    static_cast<std::int64_t>(
                        obstacles[bottom * stride + left]) +
                    static_cast<std::int64_t>(
                        obstacles[top * stride + left]);

                if (count > 0) {
                    block(cell);
                }
            }
        }

        return !stop.stop_requested();
    }

    [[nodiscard]] static bool can_connect(
        const NavigationCell& first,
        const NavigationCell& second,
        const NavigationSettings& navigation)
        noexcept
    {
        if (!first.traversable ||
            !second.traversable) {
            return false;
        }

        const double difference =
            std::abs(
                static_cast<double>(
                    first.elevation) -
                static_cast<double>(
                    second.elevation));

        return difference <=
            static_cast<double>(
                navigation.maximum_step_height);
    }

    [[nodiscard]] static bool assign_regions(
        const NavigationGenerationRequest& request,
        std::vector<NavigationCell>& cells,
        const std::stop_token& stop)
    {
        std::vector<std::uint32_t> queue;

        queue.reserve(
            (std::min)(
                cells.size(),
                std::size_t{4096}));

        for (std::size_t i = 0;
             i < cells.size();
             ++i) {

            if ((i & 4095U) == 0U &&
                stop.stop_requested()) {
                return false;
            }

            cells[i].region_id = 0U;
        }

        std::uint32_t region = 0U;

        for (std::size_t start = 0;
             start < cells.size();
             ++start) {

            if ((start & 4095U) == 0U &&
                stop.stop_requested()) {
                return false;
            }

            if (!cells[start].traversable ||
                cells[start].region_id != 0U) {
                continue;
            }

            if (region ==
                (std::numeric_limits<
                    std::uint32_t>::max)()) {
                return false;
            }

            ++region;

            queue.clear();

            cells[start].region_id = region;

            queue.push_back(
                static_cast<std::uint32_t>(start));

            for (std::size_t head = 0;
                 head < queue.size();
                 ++head) {

                if ((head & 1023U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                const auto current = queue[head];

                const auto x =
                    current % request.width;

                const auto y =
                    current / request.width;

                const auto visit =
                    [&](std::uint32_t nx,
                        std::uint32_t ny) {

                        const auto next =
                            cell_index(
                                request, nx, ny);

                        if (cells[next].region_id != 0U ||
                            !can_connect(
                                cells[current],
                                cells[next],
                                request.navigation)) {
                            return;
                        }

                        cells[next].region_id = region;

                        queue.push_back(
                            static_cast<std::uint32_t>(
                                next));
                    };

                if (x > 0U) {
                    visit(x - 1U, y);
                }

                if (x + 1U < request.width) {
                    visit(x + 1U, y);
                }

                if (y > 0U) {
                    visit(x, y - 1U);
                }

                if (y + 1U < request.height) {
                    visit(x, y + 1U);
                }
            }
        }

        return !stop.stop_requested();
    }

    CpuNavigationSettings settings_{};
};

static_assert(
    NavigationProvider<CpuNavigationProvider>);

} // namespace mtb::stage
