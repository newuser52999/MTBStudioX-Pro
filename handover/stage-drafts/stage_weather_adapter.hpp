#pragma once

#include "stage_generation_context.hpp"
#include "stage_generation_pipeline.hpp"
#include "stage_generation_result.hpp"
#include "stage_terrain_adapter.hpp"
#include "stage_climate_adapter.hpp"
#include "stage_biome_adapter.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <numbers>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

namespace mtb::stage {

enum class WeatherType : std::uint8_t {
    Clear,
    Cloudy,
    Overcast,
    Rain,
    HeavyRain,
    Thunderstorm,
    Snow,
    Blizzard,
    Fog,
    Sandstorm,
    AshStorm,
    AcidRain,
    Count,
    Unknown = 255
};

struct WeatherSettings {
    bool enable_rain = true;
    bool enable_snow = true;
    bool enable_fog = true;
    bool enable_storms = true;

    float maximum_wind_speed = 100.0f;
    float maximum_precipitation = 300.0f;

    float storm_probability = 0.1f;
    float fog_probability = 0.1f;

    float simulation_time_hours = 12.0f;

    [[nodiscard]] bool valid() const noexcept {
        const auto unit = [](float value) noexcept {
            return std::isfinite(value) &&
                   value >= 0.0f &&
                   value <= 1.0f;
        };

        return std::isfinite(maximum_wind_speed) &&
               maximum_wind_speed >= 0.0f &&
               std::isfinite(maximum_precipitation) &&
               maximum_precipitation >= 0.0f &&
               unit(storm_probability) &&
               unit(fog_probability) &&
               std::isfinite(simulation_time_hours) &&
               simulation_time_hours >= 0.0f;
    }
};

struct WeatherCell {
    WeatherType type = WeatherType::Unknown;

    // Degrees Celsius.
    float temperature = 0.0f;

    // Normalised values: [0, 1].
    float humidity = 0.0f;
    float cloud_coverage = 0.0f;
    float fog_density = 0.0f;
    float storm_intensity = 0.0f;

    // Metres per second.
    float wind_speed = 0.0f;

    // Radians: [0, 2*pi).
    float wind_direction = 0.0f;

    // Millimetres per hour.
    float precipitation = 0.0f;

    // Hectopascals.
    float atmospheric_pressure = 1013.25f;

    [[nodiscard]] bool valid(
        const WeatherSettings& settings) const noexcept
    {
        constexpr float two_pi = 2.0f * std::numbers::pi_v<float>;

        const auto unit = [](float value) noexcept {
            return std::isfinite(value) &&
                   value >= 0.0f &&
                   value <= 1.0f;
        };

        if (static_cast<std::uint8_t>(type) >=
            static_cast<std::uint8_t>(WeatherType::Count)) {
            return false;
        }

        using enum WeatherType;

        if (!settings.enable_rain &&
            (type == Rain || type == HeavyRain || type == AcidRain)) {
            return false;
        }

        if (!settings.enable_snow &&
            (type == Snow || type == Blizzard)) {
            return false;
        }

        if (!settings.enable_fog &&
            (type == Fog || fog_density != 0.0f)) {
            return false;
        }

        if (!settings.enable_storms &&
            (type == Thunderstorm ||
             type == Blizzard ||
             type == Sandstorm ||
             type == AshStorm ||
             storm_intensity != 0.0f)) {
            return false;
        }

        return std::isfinite(temperature) &&
               unit(humidity) &&
               unit(cloud_coverage) &&
               unit(fog_density) &&
               unit(storm_intensity) &&
               std::isfinite(wind_speed) &&
               wind_speed >= 0.0f &&
               wind_speed <= settings.maximum_wind_speed &&
               std::isfinite(wind_direction) &&
               wind_direction >= 0.0f &&
               wind_direction < two_pi &&
               std::isfinite(precipitation) &&
               precipitation >= 0.0f &&
               precipitation <= settings.maximum_precipitation &&
               std::isfinite(atmospheric_pressure) &&
               atmospheric_pressure >= 0.0f;
    }
};

struct WeatherGenerationRequest {
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    float cell_size = 1.0f;
    std::uint64_t seed = 0;

    WeatherSettings weather{};

    std::span<const float> terrain_heights;
    std::span<const float> climate_temperature;
    std::span<const float> climate_moisture;
    std::span<const BiomeCell> biomes;

    [[nodiscard]] constexpr std::uint64_t cell_count() const noexcept {
        return static_cast<std::uint64_t>(width) *
               static_cast<std::uint64_t>(height);
    }
};

struct WeatherGenerationOutput {
    static constexpr std::uint64_t max_cells = 1'048'576ULL;

    std::uint32_t width = 0;
    std::uint32_t height = 0;

    std::vector<WeatherCell> cells;

    [[nodiscard]] bool valid(
        const WeatherSettings& settings) const noexcept
    {
        const auto count =
            static_cast<std::uint64_t>(width) *
            static_cast<std::uint64_t>(height);

        if (!settings.valid() ||
            width == 0 ||
            height == 0 ||
            count > max_cells ||
            count != static_cast<std::uint64_t>(cells.size())) {
            return false;
        }

        return std::ranges::all_of(
            cells,
            [&settings](const WeatherCell& cell) noexcept {
                return cell.valid(settings);
            });
    }

    [[nodiscard]] std::span<const WeatherCell> weather_map() const noexcept {
        return cells;
    }
};

template<typename Provider>
concept WeatherProvider = requires(
    Provider& provider,
    const WeatherGenerationRequest& request,
    std::span<WeatherCell> destination,
    std::stop_token stop)
{
    {
        provider.generate(request, destination, stop)
    } -> std::same_as<bool>;
};

class StageWeatherAdapter final {
public:
    template<WeatherProvider Provider>
    [[nodiscard]] static bool generate(
        Provider& provider,
        GenerationContext& context,
        const TerrainGenerationOutput& terrain,
        const ClimateGenerationOutput& climate,
        const ClimateSettings& climate_settings,
        const BiomeGenerationOutput& biome,
        const WeatherSettings& weather,
        WeatherGenerationOutput& destination,
        std::stop_token stop = {})
    {
        if (context.status() != GenerationStatus::Running ||
            stop.stop_requested()) {
            return false;
        }

        const auto& settings = context.settings();

        if (!validate_settings(settings) ||
            !climate_settings.valid() ||
            !weather.valid() ||
            terrain.width != settings.width ||
            terrain.height != settings.height ||
            terrain.cell_size != settings.cell_size ||
            climate.width != terrain.width ||
            climate.height != terrain.height ||
            biome.width != terrain.width ||
            biome.height != terrain.height) {
            return false;
        }

        const auto count =
            static_cast<std::uint64_t>(terrain.width) *
            static_cast<std::uint64_t>(terrain.height);

        if (count == 0 ||
            count > WeatherGenerationOutput::max_cells ||
            !terrain.valid() ||
            !climate.valid(climate_settings) ||
            !biome.valid()) {
            return false;
        }

        const WeatherGenerationRequest request{
            .width = terrain.width,
            .height = terrain.height,
            .cell_size = terrain.cell_size,
            .seed = context.seed_for(GenerationLayer::Weather),
            .weather = weather,
            .terrain_heights = terrain.heightmap(),
            .climate_temperature = climate.temperature_map(),
            .climate_moisture = climate.moisture_map(),
            .biomes = biome.biome_map()
        };

        WeatherGenerationOutput pending{
            .width = request.width,
            .height = request.height,
            .cells = {}
        };

        constexpr float unset = std::numeric_limits<float>::quiet_NaN();

        const WeatherCell uninitialised{
            .type = WeatherType::Unknown,
            .temperature = unset,
            .humidity = unset,
            .cloud_coverage = unset,
            .fog_density = unset,
            .storm_intensity = unset,
            .wind_speed = unset,
            .wind_direction = unset,
            .precipitation = unset,
            .atmospheric_pressure = unset
        };

        try {
            pending.cells.resize(
                static_cast<std::size_t>(count),
                uninitialised);
        } catch (const std::bad_alloc&) {
            return false;
        }

        if (context.cancelled() || stop.stop_requested()) {
            return false;
        }

        const bool success = provider.generate(
            request,
            std::span<WeatherCell>{pending.cells},
            stop);

        if (!success ||
            context.cancelled() ||
            stop.stop_requested() ||
            !pending.valid(weather)) {
            return false;
        }

        if (context.cancelled() || stop.stop_requested()) {
            return false;
        }

        destination = std::move(pending);
        return true;
    }

    template<WeatherProvider Provider>
    [[nodiscard]] static bool wire(
        StageGenerationPipeline& pipeline,
        Provider& provider,
        const TerrainGenerationOutput& terrain,
        const ClimateGenerationOutput& climate,
        ClimateSettings climate_settings,
        const BiomeGenerationOutput& biome,
        WeatherSettings weather,
        WeatherGenerationOutput& output,
        StageGenerationResult& result)
    {
        return pipeline.register_layer(
            GenerationLayer::Weather,
            [&provider,
             &terrain,
             &climate,
             climate_settings,
             &biome,
             weather,
             &output,
             &result](
                GenerationContext& context,
                std::uint64_t,
                std::stop_token stop) -> bool
            {
                const auto start = std::chrono::steady_clock::now();

                WeatherGenerationOutput pending;
                const bool success = generate(
                    provider,
                    context,
                    terrain,
                    climate,
                    climate_settings,
                    biome,
                    weather,
                    pending,
                    stop);

                const auto elapsed =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now() - start);

                if (!success) {
                    result.add_diagnostic(
                        context.cancelled() || stop.stop_requested()
                            ? DiagnosticSeverity::Information
                            : DiagnosticSeverity::Error,
                        GenerationLayer::Weather,
                        "Weather generation did not complete.");
                    return false;
                }

                result.layers.push_back({
                    .layer = GenerationLayer::Weather,
                    .completed = true,
                    .generated_objects =
                        static_cast<std::uint64_t>(pending.cells.size()),
                    .duration = elapsed
                });

                output = std::move(pending);
                return true;
            });
    }
};

} // namespace mtb::stage
