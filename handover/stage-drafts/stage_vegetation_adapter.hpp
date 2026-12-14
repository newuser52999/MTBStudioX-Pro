#pragma once

#include "stage_generation_context.hpp"
#include "stage_generation_pipeline.hpp"
#include "stage_generation_result.hpp"
#include "stage_terrain_adapter.hpp"
#include "stage_biome_adapter.hpp"
#include "stage_water_adapter.hpp"
#include "stage_asset_database_adapter.hpp"

#include <chrono>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <new>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

namespace mtb::stage {

enum class VegetationType : std::uint8_t {
    Grass,
    Tree,
    Shrub,
    Flower,
    Fern,
    Moss,
    Mushroom,
    Cactus,
    Bamboo,
    Mangrove,
    AquaticPlant,
    AlienPlant,
    DeadTree,
    Count
};

struct VegetationSettings {
    bool enable_trees = true;
    bool enable_grass = true;
    bool enable_shrubs = true;
    bool enable_flowers = true;
    bool enable_aquatic_plants = true;

    float density_multiplier = 1.0f;

    float minimum_scale = 0.25f;
    float maximum_scale = 4.0f;

    float maximum_slope_degrees = 45.0f;
    float maximum_water_depth = 10.0f;

    std::size_t maximum_instances = 250'000;

    [[nodiscard]] bool valid() const noexcept {
        constexpr std::size_t hard_limit = 1'000'000;

        return std::isfinite(density_multiplier) &&
               density_multiplier >= 0.0f &&
               density_multiplier <= 10.0f &&
               std::isfinite(minimum_scale) &&
               minimum_scale > 0.0f &&
               std::isfinite(maximum_scale) &&
               maximum_scale >= minimum_scale &&
               std::isfinite(maximum_slope_degrees) &&
               maximum_slope_degrees >= 0.0f &&
               maximum_slope_degrees <= 90.0f &&
               std::isfinite(maximum_water_depth) &&
               maximum_water_depth >= 0.0f &&
               maximum_instances > 0 &&
               maximum_instances <= hard_limit;
    }

    [[nodiscard]] constexpr bool enabled(VegetationType type) const noexcept {
        using enum VegetationType;

        switch (type) {
        case Tree:
        case Bamboo:
        case DeadTree:
            return enable_trees;

        case Grass:
        case Moss:
            return enable_grass;

        case Shrub:
        case Fern:
        case Cactus:
            return enable_shrubs;

        case Flower:
            return enable_flowers;

        case AquaticPlant:
        case Mangrove:
            return enable_aquatic_plants;

        case Mushroom:
        case AlienPlant:
            return true;

        default:
            return false;
        }
    }
};

struct VegetationInstance {
    VegetationType type = VegetationType::Grass;

    std::uint32_t cell_x = 0;
    std::uint32_t cell_y = 0;

    float slope_degrees = 0.0f;
    float scale = 1.0f;

    StageAssetReference asset;

    [[nodiscard]] bool valid(
        const VegetationSettings& settings,
        std::uint32_t width,
        std::uint32_t height) const noexcept
    {
        return settings.enabled(type) &&
               cell_x < width &&
               cell_y < height &&
               std::isfinite(slope_degrees) &&
               slope_degrees >= 0.0f &&
               slope_degrees <= settings.maximum_slope_degrees &&
               std::isfinite(scale) &&
               scale >= settings.minimum_scale &&
               scale <= settings.maximum_scale &&
               asset.valid() &&
               asset.asset_type == "vegetation";
    }
};

struct VegetationGenerationRequest {
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    float cell_size = 1.0f;
    std::uint64_t seed = 0;

    VegetationSettings vegetation{};

    std::span<const float> terrain_heights;
    std::span<const BiomeCell> biomes;
    std::span<const WaterCell> water;
};

class VegetationInstanceBuffer final {
public:
    explicit VegetationInstanceBuffer(std::size_t maximum_instances) noexcept
        : maximum_instances_(maximum_instances)
    {
    }

    [[nodiscard]] bool append(VegetationInstance instance) {
        if (instances_.size() >= maximum_instances_) {
            overflowed_ = true;
            return false;
        }

        instances_.push_back(std::move(instance));
        return true;
    }

    [[nodiscard]] bool overflowed() const noexcept {
        return overflowed_;
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return instances_.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return instances_.empty();
    }

    [[nodiscard]] std::span<const VegetationInstance> instances() const noexcept {
        return instances_;
    }

    [[nodiscard]] std::vector<VegetationInstance> release() && noexcept {
        return std::move(instances_);
    }

private:
    std::size_t maximum_instances_;
    bool overflowed_ = false;
    std::vector<VegetationInstance> instances_;
};

template<typename Provider>
concept VegetationProvider = requires(
    Provider& provider,
    const VegetationGenerationRequest& request,
    VegetationInstanceBuffer& destination,
    std::stop_token stop)
{
    {
        provider.generate(request, destination, stop)
    } -> std::same_as<bool>;
};

class StageVegetationAdapter final {
public:
    template<VegetationProvider Provider>
    [[nodiscard]] static bool generate(
        Provider& provider,
        GenerationContext& context,
        const TerrainGenerationOutput& terrain,
        const BiomeGenerationOutput& biome,
        const WaterGenerationOutput& water,
        const WaterSettings& water_settings,
        const VegetationSettings& vegetation,
        std::vector<VegetationInstance>& destination,
        std::stop_token stop = {})
    {
        if (context.status() != GenerationStatus::Running ||
            stop.stop_requested()) {
            return false;
        }

        const auto& settings = context.settings();

        if (!validate_settings(settings) ||
            !vegetation.valid() ||
            terrain.width != settings.width ||
            terrain.height != settings.height ||
            terrain.cell_size != settings.cell_size ||
            biome.width != terrain.width ||
            biome.height != terrain.height) {
            return false;
        }

        if (settings.generate_water &&
            (!water_settings.valid() ||
             water.width != terrain.width ||
             water.height != terrain.height)) {
            return false;
        }

        if (!terrain.valid() || !biome.valid()) {
            return false;
        }

        if (settings.generate_water && !water.valid(water_settings)) {
            return false;
        }

        const VegetationGenerationRequest request{
            .width = terrain.width,
            .height = terrain.height,
            .cell_size = terrain.cell_size,
            .seed = context.seed_for(GenerationLayer::Vegetation),
            .vegetation = vegetation,
            .terrain_heights = terrain.heightmap(),
            .biomes = biome.biome_map(),
            .water = settings.generate_water
                ? water.water_map()
                : std::span<const WaterCell>{}
        };

        VegetationInstanceBuffer pending(vegetation.maximum_instances);

        if (context.cancelled() || stop.stop_requested()) {
            return false;
        }

        try {
            if (!provider.generate(request, pending, stop) ||
                pending.overflowed() ||
                context.cancelled() ||
                stop.stop_requested()) {
                return false;
            }
        } catch (const std::bad_alloc&) {
            return false;
        }

        std::size_t checked = 0;
        for (const auto& instance : pending.instances()) {
            if ((checked++ & 255U) == 0U &&
                (context.cancelled() || stop.stop_requested())) {
                return false;
            }

            if (!instance.valid(vegetation, terrain.width, terrain.height)) {
                return false;
            }

            const auto index =
                static_cast<std::size_t>(instance.cell_y) * terrain.width +
                instance.cell_x;

            const auto& biome_cell = biome.cells[index];
            if (biome_cell.vegetation_density <= 0.0f ||
                vegetation.density_multiplier == 0.0f) {
                return false;
            }

            if (settings.generate_water) {
                const auto& water_cell = water.cells[index];
                const bool aquatic =
                    instance.type == VegetationType::AquaticPlant ||
                    instance.type == VegetationType::Mangrove;

                if (water_cell.depth > 0.0f && !aquatic) {
                    return false;
                }

                if (aquatic && water_cell.depth > vegetation.maximum_water_depth) {
                    return false;
                }

                if (instance.type == VegetationType::AquaticPlant &&
                    water_cell.depth <= 0.0f) {
                    return false;
                }
            }
        }

        if (context.cancelled() || stop.stop_requested()) {
            return false;
        }

        destination = std::move(pending).release();
        return true;
    }

    template<
        VegetationProvider Provider,
        StageAssetDatabase Database>
    [[nodiscard]] static bool wire(
        StageGenerationPipeline& pipeline,
        Provider& provider,
        const Database& database,
        const TerrainGenerationOutput& terrain,
        const BiomeGenerationOutput& biome,
        const WaterGenerationOutput& water,
        WaterSettings water_settings,
        VegetationSettings vegetation,
        StageAssetSettings asset_settings,
        std::vector<VegetationInstance>& output,
        StageGenerationResult& result)
    {
        return pipeline.register_layer(
            GenerationLayer::Vegetation,
            [&provider,
             &database,
             &terrain,
             &biome,
             &water,
             water_settings,
             vegetation,
             asset_settings,
             &output,
             &result](
                GenerationContext& context,
                std::uint64_t,
                std::stop_token stop) -> bool
            {
                const auto start = std::chrono::steady_clock::now();

                const auto record_failure =
                    [&context, &stop, &result](const char* message) {
                        result.add_diagnostic(
                            context.cancelled() || stop.stop_requested()
                                ? DiagnosticSeverity::Information
                                : DiagnosticSeverity::Error,
                            GenerationLayer::Vegetation,
                            message);
                        return false;
                    };

                std::vector<VegetationInstance> pending;
                const bool generated = generate(
                    provider,
                    context,
                    terrain,
                    biome,
                    water,
                    water_settings,
                    vegetation,
                    pending,
                    stop);

                if (!generated) {
                    return record_failure("Vegetation generation failed.");
                }

                if (!asset_settings.valid() ||
                    result.assets.size() > asset_settings.maximum_assets ||
                    pending.size() >
                        asset_settings.maximum_assets - result.assets.size()) {
                    return record_failure(
                        "Vegetation asset count exceeds asset limits.");
                }

                try {
                    std::vector<StageAssetReference> assets;
                    assets.reserve(pending.size());

                    for (const auto& instance : pending) {
                        assets.push_back(instance.asset);
                    }

                    if (context.cancelled() || stop.stop_requested()) {
                        return record_failure(
                            "Vegetation asset validation cancelled.");
                    }

                    if (!StageAssetDatabaseAdapter::validate_assets(
                            database,
                            assets,
                            asset_settings,
                            context,
                            stop)) {
                        return record_failure(
                            "Vegetation asset validation failed.");
                    }

                    result.assets.reserve(result.assets.size() + assets.size());
                    result.layers.reserve(result.layers.size() + 1);

                    if (context.cancelled() || stop.stop_requested()) {
                        return record_failure("Vegetation commit cancelled.");
                    }

                    const auto generated_count =
                        static_cast<std::uint64_t>(pending.size());

                    for (auto& asset : assets) {
                        result.assets.push_back(std::move(asset));
                    }

                    const auto elapsed =
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now() - start);

                    result.layers.push_back({
                        .layer = GenerationLayer::Vegetation,
                        .completed = true,
                        .generated_objects = generated_count,
                        .duration = elapsed
                    });

                    output = std::move(pending);
                    return true;
                } catch (const std::bad_alloc&) {
                    return record_failure(
                        "Vegetation generation ran out of memory.");
                }
            });
    }
};

} // namespace mtb::stage
