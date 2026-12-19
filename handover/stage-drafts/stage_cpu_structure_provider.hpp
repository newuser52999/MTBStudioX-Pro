#pragma once

#include "stage_structure_adapter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

namespace mtb::stage {

enum class StructurePreset : std::uint8_t {
    Mixed,
    Village,
    City,
    Medieval,
    Industrial,
    Transport,
    Ancient,
    Count
};

struct CpuStructureSettings {
    StructurePreset preset = StructurePreset::Mixed;

    double placement_probability = 0.025;
    double minimum_structure_height = 0.5;
    double maximum_structure_height = 300.0;

    double minimum_water_clearance = 0.5;

    std::uint32_t placement_spacing = 4;

    std::string asset_prefix = "structure.";
    std::string collision_prefix = "collision.structure.";

    [[nodiscard]] bool valid() const noexcept {
        return
            static_cast<std::uint8_t>(preset) <
                static_cast<std::uint8_t>(
                    StructurePreset::Count) &&

            std::isfinite(placement_probability) &&
            placement_probability >= 0.0 &&
            placement_probability <= 1.0 &&

            std::isfinite(minimum_structure_height) &&
            minimum_structure_height > 0.0 &&

            std::isfinite(maximum_structure_height) &&
            maximum_structure_height >=
                minimum_structure_height &&
            maximum_structure_height <= 2000.0 &&

            std::isfinite(minimum_water_clearance) &&
            minimum_water_clearance >= 0.0 &&
            minimum_water_clearance <= 100.0 &&

            placement_spacing >= 1U &&
            placement_spacing <= 1024U &&

            !asset_prefix.empty() &&
            !collision_prefix.empty();
    }
};

class CpuStructureProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        16'777'216ULL;

    CpuStructureProvider() = default;

    explicit CpuStructureProvider(
        CpuStructureSettings settings) noexcept
        : settings_(std::move(settings))
    {
    }

    // Configure only while generation is idle.
    [[nodiscard]] bool configure(
        CpuStructureSettings settings) noexcept
    {
        if (!settings.valid()) {
            return false;
        }

        settings_ = std::move(settings);
        return true;
    }

    [[nodiscard]] const CpuStructureSettings&
    settings() const noexcept
    {
        return settings_;
    }

    [[nodiscard]] bool generate(
        const StructureGenerationRequest& request,
        StructureInstanceBuffer& destination,
        std::stop_token stop = {}) const
    {
        if (stop.stop_requested() ||
            !settings_.valid() ||
            !valid_request(request) ||
            !destination.empty() ||
            destination.overflowed()) {
            return false;
        }

        const auto& structures = request.structures;

        const double maximum_height =
            (std::min)(
                settings_.maximum_structure_height,
                static_cast<double>(
                    structures.maximum_height));

        if (maximum_height <
            settings_.minimum_structure_height) {
            return false;
        }

        if (!validate_inputs(request, stop)) {
            return false;
        }

        const double probability =
            std::clamp(
                settings_.placement_probability *
                static_cast<double>(
                    structures.density_multiplier),
                0.0,
                1.0);

        const auto limit =
            (std::min)(
                structures.maximum_instances,
                destination.remaining());

        if (probability == 0.0 || limit == 0U) {
            return !stop.stop_requested();
        }

        const auto spacing =
            settings_.placement_spacing;

        const double max_water_depth =
            static_cast<double>(
                structures.maximum_water_depth);

        const double max_slope_degrees =
            static_cast<double>(
                structures.maximum_slope_degrees);

        std::size_t generated = 0;

        for (std::uint32_t y = 0;
             y < request.height;
             y += spacing) {

            if (stop.stop_requested()) {
                return false;
            }

            std::uint32_t step_count = 0;

            for (std::uint32_t x = 0;
                 x < request.width;
                 x += spacing, ++step_count) {

                if (step_count > 0U &&
                    (step_count & 63U) == 0U &&
                    stop.stop_requested()) {
                    return false;
                }

                if (random(
                        request.seed,
                        x, y,
                        0xB101ULL) >= probability) {
                    continue;
                }

                const auto index =
                    cell_index(request, x, y);

                const double water_depth =
                    request.water.empty()
                        ? 0.0
                        : static_cast<double>(
                            request.water[index].depth);

                if (water_depth > max_water_depth) {
                    continue;
                }

                const auto type =
                    choose_type(
                        water_depth,
                        random(
                            request.seed,
                            x, y,
                            0xB102ULL));

                if (!structures.enabled(type)) {
                    continue;
                }

                const double slope =
                    terrain_slope(request, x, y);

                if (slope > max_slope_degrees) {
                    continue;
                }

                StructureInstance instance{};

                if (!create_instance(
                        request,
                        type,
                        x, y,
                        slope,
                        water_depth,
                        maximum_height,
                        instance)) {
                    return false;
                }

                if (!footprint_valid(
                        request,
                        instance,
                        stop)) {

                    if (stop.stop_requested()) {
                        return false;
                    }

                    continue;
                }

                if (!instance.valid(
                        structures,
                        request.width,
                        request.height)) {
                    return false;
                }

                if (!destination.append(
                        std::move(instance))) {
                    return false;
                }

                ++generated;

                if (generated >= limit) {
                    return !stop.stop_requested();
                }
            }
        }

        return !stop.stop_requested();
    }

private:
    struct Dimensions {
        double width;
        double length;
        double height;
    };

    [[nodiscard]] static bool fits_float(
        double value) noexcept
    {
        return std::isfinite(value) &&
               std::abs(value) <=
                   static_cast<double>(
                       (std::numeric_limits<float>::max)());
    }

    [[nodiscard]] static bool valid_request(
        const StructureGenerationRequest& request)
        noexcept
    {
        if (request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U ||
            !request.structures.valid() ||
            !std::isfinite(request.cell_size) ||
            request.cell_size <= 0.0f) {
            return false;
        }

        const auto cells = request.cell_count();

        return cells <= maximum_cells &&

               cells == static_cast<std::uint64_t>(
                   request.terrain_heights.size()) &&

               (request.water.empty() ||
                cells == static_cast<std::uint64_t>(
                    request.water.size())) &&

               fits_float(
                   static_cast<double>(request.width) *
                   static_cast<double>(request.cell_size)) &&

               fits_float(
                   static_cast<double>(request.height) *
                   static_cast<double>(request.cell_size));
    }

    [[nodiscard]] static bool validate_inputs(
        const StructureGenerationRequest& request,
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
                const auto& water = request.water[i];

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

        return !stop.stop_requested();
    }

    [[nodiscard]] static constexpr double random(
        std::uint64_t seed,
        std::uint32_t x,
        std::uint32_t y,
        std::uint64_t salt) noexcept
    {
        const auto coordinates =
            (static_cast<std::uint64_t>(x) << 32U) |
            static_cast<std::uint64_t>(y);

        return static_cast<double>(
            random_unit(
                mix_seed(seed ^ coordinates ^ salt)));
    }

    [[nodiscard]] static std::size_t cell_index(
        const StructureGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        return static_cast<std::size_t>(y) *
                   static_cast<std::size_t>(
                       request.width) +
               static_cast<std::size_t>(x);
    }

    [[nodiscard]] static double elevation(
        const StructureGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        return static_cast<double>(
            request.terrain_heights[
                cell_index(request, x, y)]);
    }

    [[nodiscard]] static double terrain_slope(
        const StructureGenerationRequest& request,
        std::uint32_t x,
        std::uint32_t y) noexcept
    {
        const auto left = x > 0U ? x - 1U : x;

        const auto right =
            x + 1U < request.width ? x + 1U : x;

        const auto top = y > 0U ? y - 1U : y;

        const auto bottom =
            y + 1U < request.height ? y + 1U : y;

        const double cell_size =
            static_cast<double>(request.cell_size);

        const double dx =
            static_cast<double>(right - left) *
            cell_size;

        const double dy =
            static_cast<double>(bottom - top) *
            cell_size;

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

    [[nodiscard]] static constexpr bool
    water_compatible(StructureType type) noexcept
    {
        using enum StructureType;

        return type == Bridge ||
               type == Harbour ||
               type == Platform;
    }

    [[nodiscard]] StructureType choose_type(
        double water_depth,
        double value) const noexcept
    {
        using S = StructureType;
        using P = StructurePreset;

        if (water_depth > 0.0) {
            if (value < 0.45) return S::Bridge;
            if (value < 0.80) return S::Harbour;
            return S::Platform;
        }

        switch (settings_.preset) {
            case P::Village:
                if (value < 0.60) return S::House;
                if (value < 0.85) return S::Farm;
                return S::Fence;

            case P::City:
                if (value < 0.40) return S::Building;
                if (value < 0.65) return S::House;
                if (value < 0.85) return S::Skyscraper;
                return S::Tower;

            case P::Medieval:
                if (value < 0.40) return S::House;
                if (value < 0.65) return S::Castle;
                if (value < 0.85) return S::Wall;
                return S::Tower;

            case P::Industrial:
                if (value < 0.45) return S::Factory;
                if (value < 0.80) return S::Warehouse;
                return S::Tower;

            case P::Transport:
                if (value < 0.40) return S::Road;
                if (value < 0.65) return S::Railway;
                if (value < 0.85) return S::Tunnel;
                return S::Airport;

            case P::Ancient:
                if (value < 0.40) return S::Temple;
                if (value < 0.75) return S::Ruin;
                return S::Monument;

            case P::Mixed:
            case P::Count: {
                constexpr std::array types{
                    S::House,
                    S::Building,
                    S::Farm,
                    S::Factory,
                    S::Warehouse,
                    S::Temple,
                    S::Castle,
                    S::Ruin,
                    S::Tower,
                    S::Monument
                };

                const auto index =
                    (std::min)(
                        static_cast<std::size_t>(
                            value *
                            static_cast<double>(
                                types.size())),
                        types.size() - 1U);

                return types[index];
            }
        }

        return S::House;
    }

    [[nodiscard]] static constexpr Dimensions
    dimensions(StructureType type) noexcept
    {
        using enum StructureType;

        switch (type) {
            case House:      return {8, 10, 6};
            case Building:   return {20, 20, 25};
            case Skyscraper: return {30, 30, 150};
            case Bridge:     return {8, 32, 4};
            case Tunnel:     return {8, 24, 6};
            case Temple:     return {20, 30, 15};
            case Castle:     return {40, 40, 25};
            case Ruin:       return {15, 15, 5};
            case Factory:    return {30, 40, 12};
            case Warehouse:  return {20, 30, 8};
            case Farm:       return {20, 25, 5};
            case Tower:      return {8, 8, 30};
            case Road:       return {6, 16, 0.5};
            case Railway:    return {4, 16, 0.5};
            case Harbour:    return {20, 30, 4};
            case Airport:    return {60, 100, 1};
            case Wall:       return {2, 12, 5};
            case Fence:      return {1, 8, 2};
            case Platform:   return {12, 12, 3};
            case Monument:   return {8, 8, 12};
            default:         return {1, 1, 1};
        }
    }

    [[nodiscard]] static constexpr std::string_view
    type_name(StructureType type) noexcept
    {
        using enum StructureType;

        switch (type) {
            case House:      return "house";
            case Building:   return "building";
            case Skyscraper: return "skyscraper";
            case Bridge:     return "bridge";
            case Tunnel:     return "tunnel";
            case Temple:     return "temple";
            case Castle:     return "castle";
            case Ruin:       return "ruin";
            case Factory:    return "factory";
            case Warehouse:  return "warehouse";
            case Farm:       return "farm";
            case Tower:      return "tower";
            case Road:       return "road";
            case Railway:    return "railway";
            case Harbour:    return "harbour";
            case Airport:    return "airport";
            case Wall:       return "wall";
            case Fence:      return "fence";
            case Platform:   return "platform";
            case Monument:   return "monument";
            default:         return {};
        }
    }

    [[nodiscard]] static std::string
    prefixed_asset_id(
        std::string_view prefix,
        std::string_view name)
    {
        std::string result;
        result.reserve(prefix.size() + name.size());
        result.append(prefix);
        result.append(name);
        return result;
    }

    [[nodiscard]] static bool footprint_valid(
        const StructureGenerationRequest& request,
        const StructureInstance& instance,
        const std::stop_token& stop) noexcept
    {
        const double cell =
            static_cast<double>(request.cell_size);

        const double center_x =
            (static_cast<double>(instance.cell_x) + 0.5) *
            cell;

        const double center_y =
            (static_cast<double>(instance.cell_y) + 0.5) *
            cell;

        const double half_width =
            static_cast<double>(instance.width) * 0.5;

        const double half_length =
            static_cast<double>(instance.length) * 0.5;

        const double left = center_x - half_width;
        const double right = center_x + half_width;

        const double top = center_y - half_length;
        const double bottom = center_y + half_length;

        if (left < 0.0 ||
            top < 0.0 ||
            right >
                static_cast<double>(request.width) * cell ||
            bottom >
                static_cast<double>(request.height) * cell) {
            return false;
        }

        const auto x0 =
            static_cast<std::uint32_t>(
                std::floor(left / cell));

        const auto y0 =
            static_cast<std::uint32_t>(
                std::floor(top / cell));

        const auto x1 =
            (std::min)(
                request.width,
                static_cast<std::uint32_t>(
                    std::ceil(right / cell)));

        const auto y1 =
            (std::min)(
                request.height,
                static_cast<std::uint32_t>(
                    std::ceil(bottom / cell)));

        if (x0 >= x1 || y0 >= y1) {
            return false;
        }

        const double max_slope =
            static_cast<double>(
                request.structures.maximum_slope_degrees);

        const float max_water_depth =
            request.structures.maximum_water_depth;

        const bool allow_water =
            water_compatible(instance.type);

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

                if (terrain_slope(request, x, y) >
                    max_slope) {
                    return false;
                }

                if (!request.water.empty()) {
                    const auto& water =
                        request.water[
                            cell_index(request, x, y)];

                    if (water.depth > 0.0f &&
                        !allow_water) {
                        return false;
                    }

                    if (water.depth > max_water_depth) {
                        return false;
                    }
                }
            }
        }

        return !stop.stop_requested();
    }

    [[nodiscard]] bool create_instance(
        const StructureGenerationRequest& request,
        StructureType type,
        std::uint32_t x,
        std::uint32_t y,
        double slope,
        double water_depth,
        double maximum_height,
        StructureInstance& output) const
    {
        const auto name = type_name(type);

        if (name.empty()) {
            return false;
        }

        const auto base = dimensions(type);

        const double variation =
            0.80 +
            random(
                request.seed,
                x, y,
                0xB103ULL) * 0.40;

        const double width =
            base.width * variation;

        const double length =
            base.length * variation;

        const double height =
            std::clamp(
                base.height * variation,
                settings_.minimum_structure_height,
                maximum_height);

        const double cell_size =
            static_cast<double>(request.cell_size);

        const double px =
            (static_cast<double>(x) + 0.5) * cell_size;

        const double pz =
            (static_cast<double>(y) + 0.5) * cell_size;

        double py = elevation(request, x, y);

        if (water_depth > 0.0 &&
            water_compatible(type)) {

            const auto& water =
                request.water[
                    cell_index(request, x, y)];

            py =
                static_cast<double>(
                    water.surface_height) +
                settings_.minimum_water_clearance;
        }

        if (!fits_float(px) ||
            !fits_float(py) ||
            !fits_float(pz) ||
            !fits_float(width) ||
            !fits_float(length) ||
            !fits_float(height)) {
            return false;
        }

        output.type = type;
        output.cell_x = x;
        output.cell_y = y;

        output.width = static_cast<float>(width);
        output.length = static_cast<float>(length);
        output.height = static_cast<float>(height);
        output.slope_degrees = static_cast<float>(slope);

        auto& asset = output.asset;

        asset.asset_id =
            prefixed_asset_id(
                settings_.asset_prefix,
                name);

        asset.asset_type = "structure";

        asset.position_x = static_cast<float>(px);
        asset.position_y = static_cast<float>(py);
        asset.position_z = static_cast<float>(pz);

        // Axis-aligned placement for footprint validation.
        asset.rotation_x = 0.0f;
        asset.rotation_y = 0.0f;
        asset.rotation_z = 0.0f;

        // Assumes source assets use unit dimensions.
        asset.scale_x = output.width;
        asset.scale_y = output.height;
        asset.scale_z = output.length;

        if (!asset.valid()) {
            return false;
        }

        if (request.structures.enable_collision) {
            output.collision_asset = asset;

            output.collision_asset.asset_id =
                prefixed_asset_id(
                    settings_.collision_prefix,
                    name);

            output.collision_asset.asset_type =
                "collision_mesh";

            if (!output.collision_asset.valid()) {
                return false;
            }
        }

        return true;
    }

    CpuStructureSettings settings_{};
};

static_assert(StructureProvider<CpuStructureProvider>);

} // namespace mtb::stage
