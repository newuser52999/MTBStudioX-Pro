#pragma once

#include "stage_generation_context.hpp"
#include "stage_generation_pipeline.hpp"
#include "stage_generation_result.hpp"
#include "stage_terrain_adapter.hpp"
#include "stage_water_adapter.hpp"
#include "stage_asset_database_adapter.hpp"

#include <algorithm>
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

enum class StructureType : std::uint8_t {
    House,
    Building,
    Skyscraper,
    Bridge,
    Tunnel,
    Temple,
    Castle,
    Ruin,
    Factory,
    Warehouse,
    Farm,
    Tower,
    Road,
    Railway,
    Harbour,
    Airport,
    Wall,
    Fence,
    Platform,
    Monument,
    Count
};

struct StructureSettings {
    static constexpr std::size_t hard_limit = 500'000;

    bool enable_buildings = true;
    bool enable_bridges = true;
    bool enable_tunnels = true;
    bool enable_transport = true;
    bool enable_industrial = true;
    bool enable_historical = true;
    bool enable_collision = true;

    float density_multiplier = 1.0f;
    float maximum_height = 2000.0f;
    float maximum_slope_degrees = 30.0f;
    float maximum_water_depth = 100.0f;

    std::size_t maximum_instances = 100'000;

    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(density_multiplier) &&
               density_multiplier >= 0.0f &&
               density_multiplier <= 10.0f &&
               std::isfinite(maximum_height) &&
               maximum_height > 0.0f &&
               std::isfinite(maximum_slope_degrees) &&
               maximum_slope_degrees >= 0.0f &&
               maximum_slope_degrees <= 90.0f &&
               std::isfinite(maximum_water_depth) &&
               maximum_water_depth >= 0.0f &&
               maximum_instances > 0 &&
               maximum_instances <= hard_limit;
    }

    [[nodiscard]] constexpr bool enabled(StructureType type) const noexcept {
        using enum StructureType;

        switch (type) {
        case House:
        case Building:
        case Skyscraper:
        case Tower:
            return enable_buildings;

        case Bridge:
            return enable_bridges;

        case Tunnel:
            return enable_tunnels;

        case Road:
        case Railway:
        case Harbour:
        case Airport:
            return enable_transport;

        case Factory:
        case Warehouse:
        case Farm:
            return enable_industrial;

        case Temple:
        case Castle:
        case Ruin:
        case Monument:
            return enable_historical;

        case Wall:
        case Fence:
        case Platform:
            return true;

        default:
            return false;
        }
    }
};

struct StructureInstance {
    StructureType type = StructureType::Building;

    std::uint32_t cell_x = 0;
    std::uint32_t cell_y = 0;

    float width = 1.0f;
    float length = 1.0f;
    float height = 1.0f;
    float slope_degrees = 0.0f;

    StageAssetReference asset;
    StageAssetReference collision_asset;

    [[nodiscard]] bool valid(
        const StructureSettings& settings,
        std::uint32_t map_width,
        std::uint32_t map_height) const noexcept
    {
        if (!settings.enabled(type) ||
            cell_x >= map_width ||
            cell_y >= map_height ||
            !std::isfinite(width) ||
            width <= 0.0f ||
            !std::isfinite(length) ||
            length <= 0.0f ||
            !std::isfinite(height) ||
            height <= 0.0f ||
            height > settings.maximum_height ||
            !std::isfinite(slope_degrees) ||
            slope_degrees < 0.0f ||
            slope_degrees > settings.maximum_slope_degrees ||
            !asset.valid() ||
            asset.asset_type != "structure") {
            return false;
        }

        if (settings.enable_collision) {
            return collision_asset.valid() &&
                   collision_asset.asset_type == "collision_mesh";
        }

        return collision_asset.asset_id.empty();
    }
};

struct StructureGenerationRequest {
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    float cell_size = 1.0f;
    std::uint64_t seed = 0;

    StructureSettings structures{};

    std::span<const float> terrain_heights;
    std::span<const WaterCell> water;

    [[nodiscard]] constexpr std::uint64_t cell_count() const noexcept {
        return static_cast<std::uint64_t>(width) *
               static_cast<std::uint64_t>(height);
    }
};

class StructureInstanceBuffer final {
public:
    explicit StructureInstanceBuffer(std::size_t maximum_instances) noexcept
        : maximum_instances_(maximum_instances)
    {
    }

    StructureInstanceBuffer(const StructureInstanceBuffer&) = delete;
    StructureInstanceBuffer& operator=(const StructureInstanceBuffer&) = delete;
    StructureInstanceBuffer(StructureInstanceBuffer&&) = delete;
    StructureInstanceBuffer& operator=(StructureInstanceBuffer&&) = delete;

    void reserve(std::size_t count) {
        instances_.reserve((std::min)(count, maximum_instances_));
    }

    [[nodiscard]] bool append(StructureInstance instance) {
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

    [[nodiscard]] std::size_t remaining() const noexcept {
        return maximum_instances_ > instances_.size()
            ? maximum_instances_ - instances_.size()
            : 0;
    }

    [[nodiscard]] std::span<const StructureInstance> instances() const noexcept {
        return instances_;
    }

private:
    friend class StageStructureAdapter;

    [[nodiscard]] std::vector<StructureInstance> release() noexcept {
        return std::move(instances_);
    }

    const std::size_t maximum_instances_;
    bool overflowed_ = false;
    std::vector<StructureInstance> instances_;
};

template<typename Provider>
concept StructureProvider = requires(
    Provider& provider,
    const StructureGenerationRequest& request,
    StructureInstanceBuffer& destination,
    std::stop_token stop)
{
    {
        provider.generate(request, destination, stop)
    } -> std::same_as<bool>;
};

class StageStructureAdapter final {
public:
    template<StructureProvider Provider>
    [[nodiscard]] static bool generate(
        Provider& provider,
        GenerationContext& context,
        const TerrainGenerationOutput& terrain,
        const WaterGenerationOutput& water,
        const WaterSettings& water_settings,
        const StructureSettings& structures,
        std::vector<StructureInstance>& destination,
        std::stop_token stop = {})
    {
        if (context.status() != GenerationStatus::Running ||
            stop.stop_requested()) {
            return false;
        }

        const auto& settings = context.settings();

        if (!validate_settings(settings) ||
            !structures.valid() ||
            terrain.width != settings.width ||
            terrain.height != settings.height ||
            terrain.cell_size != settings.cell_size) {
            return false;
        }

        if (settings.generate_water &&
            (!water_settings.valid() ||
             water.width != terrain.width ||
             water.height != terrain.height)) {
            return false;
        }

        if (!terrain.valid() ||
            (settings.generate_water && !water.valid(water_settings))) {
            return false;
        }

        const StructureGenerationRequest request{
            .width = terrain.width,
            .height = terrain.height,
            .cell_size = terrain.cell_size,
            .seed = context.seed_for(GenerationLayer::Structures),
            .structures = structures,
            .terrain_heights = terrain.heightmap(),
            .water = settings.generate_water
                ? water.water_map()
                : std::span<const WaterCell>{}
        };

        StructureInstanceBuffer pending(structures.maximum_instances);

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

        if (!pending.empty() && structures.density_multiplier <= 0.0f) {
            return false;
        }

        const double map_width =
            static_cast<double>(terrain.width) *
            static_cast<double>(terrain.cell_size);
        const double map_length =
            static_cast<double>(terrain.height) *
            static_cast<double>(terrain.cell_size);

        std::size_t checked = 0;
        for (const auto& instance : pending.instances()) {
            if ((checked++ & 255U) == 0U &&
                (context.cancelled() || stop.stop_requested())) {
                return false;
            }

            if (!instance.valid(structures, terrain.width, terrain.height)) {
                return false;
            }

            if (static_cast<double>(instance.width) > map_width ||
                static_cast<double>(instance.length) > map_length) {
                return false;
            }

            if (settings.generate_water) {
                const auto index =
                    static_cast<std::size_t>(instance.cell_y) * terrain.width +
                    instance.cell_x;

                const auto& water_cell = water.cells[index];

                using enum StructureType;

                const bool water_compatible =
                    instance.type == Bridge ||
                    instance.type == Harbour ||
                    instance.type == Platform;

                if (water_cell.depth > 0.0f && !water_compatible) {
                    return false;
                }

                if (water_compatible &&
                    water_cell.depth > structures.maximum_water_depth) {
                    return false;
                }
            }
        }

        if (context.cancelled() || stop.stop_requested()) {
            return false;
        }

        destination = pending.release();
        return true;
    }

    template<
        StructureProvider Provider,
        StageAssetDatabase Database>
    [[nodiscard]] static bool wire(
        StageGenerationPipeline& pipeline,
        Provider& provider,
        const Database& database,
        const TerrainGenerationOutput& terrain,
        const WaterGenerationOutput& water,
        WaterSettings water_settings,
        StructureSettings structures,
        StageAssetSettings asset_settings,
        std::vector<StructureInstance>& output,
        StageGenerationResult& result)
    {
        return pipeline.register_layer(
            GenerationLayer::Structures,
            [&provider,
             &database,
             &terrain,
             &water,
             water_settings,
             structures,
             asset_settings,
             &output,
             &result](
                GenerationContext& context,
                std::uint64_t,
                std::stop_token stop) -> bool
            {
                const auto start = std::chrono::steady_clock::now();

                const auto failure =
                    [&](const char* message) {
                        result.add_diagnostic(
                            context.cancelled() || stop.stop_requested()
                                ? DiagnosticSeverity::Information
                                : DiagnosticSeverity::Error,
                            GenerationLayer::Structures,
                            message);
                        return false;
                    };

                if (!asset_settings.valid() ||
                    result.assets.size() > asset_settings.maximum_assets) {
                    return failure("Invalid structure asset limits.");
                }

                try {
                    std::vector<StructureInstance> pending;

                    if (!generate(
                            provider,
                            context,
                            terrain,
                            water,
                            water_settings,
                            structures,
                            pending,
                            stop)) {
                        return failure("Structure generation failed.");
                    }

                    const std::size_t assets_per_instance =
                        structures.enable_collision ? 2U : 1U;

                    const auto remaining =
                        asset_settings.maximum_assets - result.assets.size();

                    if (pending.size() > remaining / assets_per_instance) {
                        return failure("Structure asset limit exceeded.");
                    }

                    std::vector<StageAssetReference> assets;
                    assets.reserve(pending.size() * assets_per_instance);

                    std::size_t copied = 0;
                    for (const auto& instance : pending) {
                        if ((copied++ & 255U) == 0U &&
                            (context.cancelled() || stop.stop_requested())) {
                            return failure("Structure generation cancelled.");
                        }

                        assets.push_back(instance.asset);
                        if (structures.enable_collision) {
                            assets.push_back(instance.collision_asset);
                        }
                    }

                    if (context.cancelled() || stop.stop_requested()) {
                        return failure("Structure generation cancelled.");
                    }

                    if (!StageAssetDatabaseAdapter::validate_assets(
                            database,
                            assets,
                            asset_settings,
                            context,
                            stop)) {
                        return failure("Structure asset validation failed.");
                    }

                    result.assets.reserve(result.assets.size() + assets.size());
                    result.layers.reserve(result.layers.size() + 1);

                    if (context.cancelled() || stop.stop_requested()) {
                        return failure("Structure commit cancelled.");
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
                        .layer = GenerationLayer::Structures,
                        .completed = true,
                        .generated_objects = generated_count,
                        .duration = elapsed
                    });

                    output = std::move(pending);
                    return true;
                } catch (const std::bad_alloc&) {
                    return failure("Structure generation ran out of memory.");
                }
            });
    }
};

} // namespace mtb::stage
