#pragma once

#include "stage_vegetation_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <stop_token>
#include <string>
#include <utility>

namespace mtb::stage {

struct CpuVegetationSettings {
    double placement_probability = 0.65;
    double minimum_density = 0.05;
    double tree_probability = 0.35;
    double aquatic_probability = 0.25;

    std::string grass_asset = "vegetation.grass";
    std::string tree_asset = "vegetation.tree";
    std::string shrub_asset = "vegetation.shrub";
    std::string flower_asset = "vegetation.flower";
    std::string fern_asset = "vegetation.fern";
    std::string moss_asset = "vegetation.moss";
    std::string mushroom_asset = "vegetation.mushroom";
    std::string cactus_asset = "vegetation.cactus";
    std::string bamboo_asset = "vegetation.bamboo";
    std::string mangrove_asset = "vegetation.mangrove";
    std::string aquatic_asset = "vegetation.aquatic";
    std::string alien_asset = "vegetation.alien";
    std::string dead_tree_asset = "vegetation.dead_tree";

    [[nodiscard]] bool valid() const noexcept {
        const auto unit = [](double value) noexcept {
            return std::isfinite(value) &&
                   value >= 0.0 &&
                   value <= 1.0;
        };

        return unit(placement_probability) &&
               unit(minimum_density) &&
               unit(tree_probability) &&
               unit(aquatic_probability) &&

               !grass_asset.empty() &&
               !tree_asset.empty() &&
               !shrub_asset.empty() &&
               !flower_asset.empty() &&
               !fern_asset.empty() &&
               !moss_asset.empty() &&
               !mushroom_asset.empty() &&
               !cactus_asset.empty() &&
               !bamboo_asset.empty() &&
               !mangrove_asset.empty() &&
               !aquatic_asset.empty() &&
               !alien_asset.empty() &&
               !dead_tree_asset.empty();
    }
};

class CpuVegetationProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        16'777'216ULL;

    CpuVegetationProvider() = default;

    explicit CpuVegetationProvider(
        CpuVegetationSettings settings) noexcept
        : settings_(std::move(settings))
    {
    }

    // Configure only while generation is idle.
    [[nodiscard]] bool configure(
        CpuVegetationSettings settings) noexcept
    {
        if (!settings.valid()) {
            return false;
        }

        settings_ = std::move(settings);
        return true;
    }

    [[nodiscard]] const CpuVegetationSettings&
    settings() const noexcept
    {
        return settings_;
    }

    [[nodiscard]] bool generate(
        const VegetationGenerationRequest& request,
        VegetationInstanceBuffer& destination,
        std::stop_token stop = {}) const
    {
        if (stop.stop_requested() ||
            !settings_.valid() ||
            !valid_request(request)) {
            return false;
        }

        if (!validate_inputs(request, stop)) {
            return false;
        }

        const auto& vegetation =
            request.vegetation;

        if (vegetation.maximum_instances == 0U ||
            vegetation.density_multiplier == 0.0f ||
            settings_.placement_probability == 0.0) {
            return !stop.stop_requested();
        }

        const double max_water_depth =
            static_cast<double>(
                vegetation.maximum_water_depth);

        const double max_slope_degrees =
            static_cast<double>(
                vegetation.maximum_slope_degrees);

        const double density_multiplier =
            static_cast<double>(
                vegetation.density_multiplier);

        std::size_t generated = 0;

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

                const auto& biome =
                    request.biomes[index];

                const double density =
                    static_cast<double>(
                        biome.vegetation_density);

                if (density <= 0.0 ||
                    density < settings_.minimum_density) {
                    continue;
                }

                const double probability =
                    std::clamp(
                        (density *
                         settings_.placement_probability) *
                            density_multiplier,
                        0.0,
                        1.0);

                if (random(
                        request.seed,
                        x, y,
                        0xA101ULL) >= probability) {
                    continue;
                }

                if (!request.water.empty() &&
                    request.water[index].type == WaterType::Ice) {
                    continue;
                }

                const double water_depth =
                    request.water.empty()
                        ? 0.0
                        : static_cast<double>(
                            request.water[index].depth);

                if (water_depth > max_water_depth) {
                    continue;
                }

                const double slope =
                    slope_degrees(request, x, y);

                if (slope > max_slope_degrees) {
                    continue;
                }

                const auto type =
                    choose_type(
                        biome.type,
                        water_depth,
                        random(
                            request.seed,
                            x, y,
                            0xA102ULL));

                if (type == VegetationType::Count ||
                    !vegetation.enabled(type)) {
                    continue;
                }

                VegetationInstance instance{};

                if (!create_instance(
                        request,
                        type,
                        x, y,
                        index,
                        slope,
                        water_depth,
                        instance)) {
                    return false;
                }

                if (!instance.valid(
                        request.width,
                        request.height,
                        vegetation)) {
                    return false;
                }

                if (!destination.append(
                        std::move(instance))) {
                    return false;
                }

                ++generated;

                if (generated >=
                    vegetation.maximum_instances) {
                    return !stop.stop_requested();
                }
            }
        }

        return !stop.stop_requested();
    }

private:
    [[nodiscard]] static bool valid_request(
        const VegetationGenerationRequest& request)
        noexcept
    {
        if (request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U ||
            !request.vegetation.valid()) {
            return false;
        }

        if (!std::isfinite(request.cell_size) ||
            request.cell_size <= 0.0f) {
            return false;
        }

        const double cell_size =
            static_cast<double>(request.cell_size);

        if (!fits_float(
                (static_cast<double>(request.width) - 0.5) *
                cell_size) ||
            !fits_float(
                (static_cast<double>(request.height) - 0.5) *
                cell_size)) {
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
                   request.biomes.size()) &&

               (request.water.empty() ||
                cells == static_cast<std::uint64_t>(
                    request.water.size()));
    }

    [[nodiscard]] static bool validate_inputs(
        const VegetationGenerationRequest& request,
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
                    request.terrain_heights[i]) ||
                !request.biomes[i].valid()) {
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

    [[nodiscard]] static double terrain_at(
        const VegetationGenerationRequest& request,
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

    [[nodiscard]] static double slope_degrees(
        const VegetationGenerationRequest& request,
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

        return std::atan(std::hypot(gx, gy)) *
               180.0 / std::numbers::pi_v<double>;
    }

    [[nodiscard]] VegetationType choose_type(
        BiomeType biome,
        double water_depth,
        double value) const noexcept
    {
        using V = VegetationType;
        using B = BiomeType;

        if (water_depth > 0.0) {
            if (biome == B::Mangrove &&
                water_depth <= 1.0 &&
                value < settings_.tree_probability) {
                return V::Mangrove;
            }

            return value < settings_.aquatic_probability
                ? V::AquaticPlant
                : V::Count;
        }

        switch (biome) {
            case B::Plains:
            case B::Farmland:
                if (value < 0.10) return V::Flower;
                if (value < 0.20) return V::Shrub;
                return V::Grass;

            case B::Forest:
                if (value < settings_.tree_probability)
                    return V::Tree;
                if (value < 0.50) return V::Fern;
                if (value < 0.60) return V::Mushroom;
                if (value < 0.70) return V::Moss;
                return V::Grass;

            case B::Jungle:
                if (value < settings_.tree_probability)
                    return V::Tree;
                if (value < 0.50) return V::Bamboo;
                if (value < 0.80) return V::Fern;
                return V::Shrub;

            case B::Desert:
                return value < 0.65
                    ? V::Cactus
                    : V::Shrub;

            case B::Tundra:
            case B::Mountains:
                return value < 0.50
                    ? V::Moss
                    : V::Shrub;

            case B::Wetlands:
                return value < 0.50
                    ? V::Fern
                    : V::Grass;

            case B::Mangrove:
                return value < settings_.tree_probability
                    ? V::Mangrove
                    : V::Fern;

            case B::Volcanic:
                return value < 0.50
                    ? V::DeadTree
                    : V::Moss;

            case B::Beach:
                return V::Grass;

            case B::Urban:
                return value < 0.50
                    ? V::Tree
                    : V::Flower;

            case B::Alien:
                return V::AlienPlant;

            default:
                return V::Count;
        }
    }

    [[nodiscard]] const std::string&
    asset_id(VegetationType type) const noexcept
    {
        using enum VegetationType;

        switch (type) {
            case Grass:
                return settings_.grass_asset;
            case Tree:
                return settings_.tree_asset;
            case Shrub:
                return settings_.shrub_asset;
            case Flower:
                return settings_.flower_asset;
            case Fern:
                return settings_.fern_asset;
            case Moss:
                return settings_.moss_asset;
            case Mushroom:
                return settings_.mushroom_asset;
            case Cactus:
                return settings_.cactus_asset;
            case Bamboo:
                return settings_.bamboo_asset;
            case Mangrove:
                return settings_.mangrove_asset;
            case AquaticPlant:
                return settings_.aquatic_asset;
            case AlienPlant:
                return settings_.alien_asset;
            case DeadTree:
                return settings_.dead_tree_asset;
            default:
                return settings_.grass_asset;
        }
    }

    [[nodiscard]] static bool fits_float(
        double value) noexcept
    {
        return std::isfinite(value) &&
               std::abs(value) <=
                   static_cast<double>(
                       (std::numeric_limits<float>::max)());
    }

    [[nodiscard]] bool create_instance(
        const VegetationGenerationRequest& request,
        VegetationType type,
        std::uint32_t x,
        std::uint32_t y,
        std::size_t index,
        double slope,
        double water_depth,
        VegetationInstance& output) const
    {
        const auto& vegetation =
            request.vegetation;

        const double scale =
            std::lerp(
                static_cast<double>(
                    vegetation.minimum_scale),
                static_cast<double>(
                    vegetation.maximum_scale),
                random(
                    request.seed,
                    x, y,
                    0xA103ULL));

        const double rotation =
            random(
                request.seed,
                x, y,
                0xA104ULL) *
            360.0;

        float rotation_y =
            static_cast<float>(rotation);

        if (rotation_y >= 360.0f) {
            rotation_y = 0.0f;
        }

        const double position_x =
            (static_cast<double>(x) + 0.5) *
            static_cast<double>(request.cell_size);

        const double position_z =
            (static_cast<double>(y) + 0.5) *
            static_cast<double>(request.cell_size);

        double position_y =
            static_cast<double>(
                request.terrain_heights[index]);

        if (type == VegetationType::AquaticPlant &&
            water_depth > 0.0) {
            position_y += water_depth * 0.25;
        }

        if (!fits_float(position_x) ||
            !fits_float(position_y) ||
            !fits_float(position_z) ||
            !fits_float(scale) ||
            scale <= 0.0) {
            return false;
        }

        output.type = type;
        output.cell_x = x;
        output.cell_y = y;

        output.slope_degrees =
            static_cast<float>(slope);

        output.scale =
            static_cast<float>(scale);

        auto& asset = output.asset;

        asset.asset_id = asset_id(type);
        asset.asset_type = "vegetation";

        asset.position_x =
            static_cast<float>(position_x);

        asset.position_y =
            static_cast<float>(position_y);

        asset.position_z =
            static_cast<float>(position_z);

        asset.rotation_x = 0.0f;
        asset.rotation_y = rotation_y;
        asset.rotation_z = 0.0f;

        asset.scale_x = output.scale;
        asset.scale_y = output.scale;
        asset.scale_z = output.scale;

        return asset.valid();
    }

    CpuVegetationSettings settings_{};
};

static_assert(
    VegetationProvider<CpuVegetationProvider>);

} // namespace mtb::stage
