#pragma once

#include "stage_generation_context.hpp"
#include "stage_generation_pipeline.hpp"
#include "stage_generation_result.hpp"
#include "stage_terrain_adapter.hpp"
#include "stage_weather_adapter.hpp"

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

enum class LightingMode : std::uint8_t {
    Daylight,
    Night,
    Sunrise,
    Sunset,
    Overcast,
    Indoor,
    Underground,
    Space,
    Custom,
    Count
};

enum class ShadowMode : std::uint8_t {
    Disabled,
    Rasterised,
    RayTraced,
    Hybrid,
    Count
};

struct LightingSettings {
    LightingMode mode = LightingMode::Daylight;
    ShadowMode shadows = ShadowMode::Rasterised;

    bool enable_sun = true;
    bool enable_moon = true;
    bool enable_ambient = true;
    bool enable_fog = true;
    bool enable_hdr = true;
    bool enable_global_illumination = true;
    bool enable_weather_response = true;

    float time_of_day = 12.0f;
    float latitude_degrees = 45.0f;

    float maximum_sun_illuminance = 120'000.0f;
    float maximum_moon_illuminance = 1.0f;
    float maximum_ambient_illuminance = 30'000.0f;

    float exposure_ev = 0.0f;

    [[nodiscard]] bool valid() const noexcept {
        return static_cast<std::uint8_t>(mode) <
                   static_cast<std::uint8_t>(LightingMode::Count) &&
               static_cast<std::uint8_t>(shadows) <
                   static_cast<std::uint8_t>(ShadowMode::Count) &&
               std::isfinite(time_of_day) &&
               time_of_day >= 0.0f &&
               time_of_day < 24.0f &&
               std::isfinite(latitude_degrees) &&
               latitude_degrees >= -90.0f &&
               latitude_degrees <= 90.0f &&
               std::isfinite(maximum_sun_illuminance) &&
               maximum_sun_illuminance >= 0.0f &&
               std::isfinite(maximum_moon_illuminance) &&
               maximum_moon_illuminance >= 0.0f &&
               std::isfinite(maximum_ambient_illuminance) &&
               maximum_ambient_illuminance >= 0.0f &&
               std::isfinite(exposure_ev) &&
               exposure_ev >= -24.0f &&
               exposure_ev <= 24.0f;
    }
};

struct LightingColour {
    // Linear RGB, not gamma-encoded sRGB.
    float red = 1.0f;
    float green = 1.0f;
    float blue = 1.0f;

    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(red) &&
               std::isfinite(green) &&
               std::isfinite(blue) &&
               red >= 0.0f &&
               green >= 0.0f &&
               blue >= 0.0f &&
               red <= 1.0f &&
               green <= 1.0f &&
               blue <= 1.0f;
    }
};

struct DirectionalLight {
    // Illuminance in lux.
    float illuminance = 0.0f;

    // Azimuth and elevation in radians.
    float azimuth = 0.0f;
    float elevation = 0.0f;

    LightingColour colour{};

    [[nodiscard]] bool valid(float maximum_illuminance) const noexcept {
        constexpr float pi = std::numbers::pi_v<float>;

        return std::isfinite(illuminance) &&
               illuminance >= 0.0f &&
               illuminance <= maximum_illuminance &&
               std::isfinite(azimuth) &&
               azimuth >= 0.0f &&
               azimuth < 2.0f * pi &&
               std::isfinite(elevation) &&
               elevation >= -pi / 2.0f &&
               elevation <= pi / 2.0f &&
               colour.valid();
    }
};

struct EnvironmentLighting {
    DirectionalLight sun;
    DirectionalLight moon;

    LightingColour ambient_colour{};
    LightingColour fog_colour{};

    float ambient_illuminance = 0.0f;
    float exposure_ev = 0.0f;

    [[nodiscard]] bool valid(
        const LightingSettings& settings) const noexcept
    {
        if (!settings.valid() ||
            !sun.valid(settings.maximum_sun_illuminance) ||
            !moon.valid(settings.maximum_moon_illuminance) ||
            !ambient_colour.valid() ||
            !fog_colour.valid() ||
            !std::isfinite(ambient_illuminance) ||
            ambient_illuminance < 0.0f ||
            ambient_illuminance > settings.maximum_ambient_illuminance ||
            !std::isfinite(exposure_ev) ||
            exposure_ev < -24.0f ||
            exposure_ev > 24.0f) {
            return false;
        }

        if ((!settings.enable_sun && sun.illuminance != 0.0f) ||
            (!settings.enable_moon && moon.illuminance != 0.0f) ||
            (!settings.enable_ambient && ambient_illuminance != 0.0f)) {
            return false;
        }

        return true;
    }
};

struct LightingCell {
    // Normalised factors in [0, 1].
    float sunlight_visibility = 1.0f;
    float moonlight_visibility = 1.0f;
    float ambient_occlusion = 0.0f;
    float shadow_strength = 0.0f;
    float fog_density = 0.0f;
    float cloud_attenuation = 0.0f;

    [[nodiscard]] bool valid(
        const LightingSettings& settings) const noexcept
    {
        const auto unit = [](float value) noexcept {
            return std::isfinite(value) &&
                   value >= 0.0f &&
                   value <= 1.0f;
        };

        if (!unit(sunlight_visibility) ||
            !unit(moonlight_visibility) ||
            !unit(ambient_occlusion) ||
            !unit(shadow_strength) ||
            !unit(fog_density) ||
            !unit(cloud_attenuation)) {
            return false;
        }

        if ((!settings.enable_sun && sunlight_visibility != 0.0f) ||
            (!settings.enable_moon && moonlight_visibility != 0.0f) ||
            (!settings.enable_fog && fog_density != 0.0f) ||
            (!settings.enable_weather_response && cloud_attenuation != 0.0f) ||
            (settings.shadows == ShadowMode::Disabled && shadow_strength != 0.0f)) {
            return false;
        }

        return true;
    }
};

struct LightingGenerationRequest {
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    float cell_size = 1.0f;
    std::uint64_t seed = 0;

    LightingSettings lighting{};

    std::span<const float> terrain_heights;
    std::span<const WeatherCell> weather;

    [[nodiscard]] constexpr std::uint64_t cell_count() const noexcept {
        return static_cast<std::uint64_t>(width) *
               static_cast<std::uint64_t>(height);
    }
};

struct LightingGenerationOutput {
    static constexpr std::uint64_t max_cells = 4'194'304ULL;

    std::uint32_t width = 0;
    std::uint32_t height = 0;

    float cell_size = 1.0f;

    EnvironmentLighting environment{};

    std::vector<LightingCell> cells;

    [[nodiscard]] bool valid(
        const LightingSettings& settings) const noexcept
    {
        const auto count =
            static_cast<std::uint64_t>(width) *
            static_cast<std::uint64_t>(height);

        if (width == 0 ||
            height == 0 ||
            !std::isfinite(cell_size) ||
            cell_size <= 0.0f ||
            count > max_cells ||
            count != static_cast<std::uint64_t>(cells.size()) ||
            !environment.valid(settings)) {
            return false;
        }

        return std::ranges::all_of(
            cells,
            [&settings](const LightingCell& cell) noexcept {
                return cell.valid(settings);
            });
    }

    [[nodiscard]] bool empty() const noexcept {
        return cells.empty();
    }

    [[nodiscard]] std::span<const LightingCell> lighting_map() const noexcept {
        return cells;
    }

    [[nodiscard]] const LightingCell* sample(
        std::uint32_t x,
        std::uint32_t y) const noexcept
    {
        if (x >= width || y >= height) {
            return nullptr;
        }

        const auto index =
            static_cast<std::uint64_t>(y) * width + x;

        if (index >= static_cast<std::uint64_t>(cells.size())) {
            return nullptr;
        }

        return &cells[static_cast<std::size_t>(index)];
    }
};

template<typename Provider>
concept LightingProvider = requires(
    Provider& provider,
    const LightingGenerationRequest& request,
    EnvironmentLighting& environment,
    std::span<LightingCell> destination,
    std::stop_token stop)
{
    {
        provider.generate(request, environment, destination, stop)
    } -> std::same_as<bool>;
};

class StageLightingAdapter final {
public:
    template<LightingProvider Provider>
    [[nodiscard]] static bool generate(
        Provider& provider,
        GenerationContext& context,
        const TerrainGenerationOutput& terrain,
        const WeatherGenerationOutput& weather,
        const WeatherSettings& weather_settings,
        const LightingSettings& lighting,
        LightingGenerationOutput& destination,
        std::stop_token stop = {})
    {
        if (context.status() != GenerationStatus::Running ||
            stop.stop_requested()) {
            return false;
        }

        const auto& settings = context.settings();

        if (!validate_settings(settings) ||
            !lighting.valid() ||
            terrain.width != settings.width ||
            terrain.height != settings.height ||
            terrain.cell_size != settings.cell_size) {
            return false;
        }

        const auto count =
            static_cast<std::uint64_t>(terrain.width) *
            static_cast<std::uint64_t>(terrain.height);

        if (count == 0 || count > LightingGenerationOutput::max_cells) {
            return false;
        }

        const bool use_weather =
            settings.generate_weather &&
            lighting.enable_weather_response;

        if (use_weather &&
            (!weather_settings.valid() ||
             weather.width != terrain.width ||
             weather.height != terrain.height)) {
            return false;
        }

        if (!terrain.valid() ||
            (use_weather && !weather.valid(weather_settings))) {
            return false;
        }

        const LightingGenerationRequest request{
            .width = terrain.width,
            .height = terrain.height,
            .cell_size = terrain.cell_size,
            .seed = context.seed_for(GenerationLayer::Lighting),
            .lighting = lighting,
            .terrain_heights = terrain.heightmap(),
            .weather = use_weather
                ? weather.weather_map()
                : std::span<const WeatherCell>{}
        };

        constexpr float unset = std::numeric_limits<float>::quiet_NaN();

        const LightingColour unset_colour{
            .red = unset,
            .green = unset,
            .blue = unset
        };

        const DirectionalLight unset_light{
            .illuminance = unset,
            .azimuth = unset,
            .elevation = unset,
            .colour = unset_colour
        };

        LightingGenerationOutput pending{
            .width = request.width,
            .height = request.height,
            .cell_size = request.cell_size,
            .environment = {
                .sun = unset_light,
                .moon = unset_light,
                .ambient_colour = unset_colour,
                .fog_colour = unset_colour,
                .ambient_illuminance = unset,
                .exposure_ev = unset
            },
            .cells = {}
        };

        const LightingCell uninitialised{
            .sunlight_visibility = unset,
            .moonlight_visibility = unset,
            .ambient_occlusion = unset,
            .shadow_strength = unset,
            .fog_density = unset,
            .cloud_attenuation = unset
        };

        try {
            pending.cells.resize(
                static_cast<std::size_t>(count),
                uninitialised);

            if (context.cancelled() || stop.stop_requested()) {
                return false;
            }

            if (!provider.generate(
                    request,
                    pending.environment,
                    std::span<LightingCell>{pending.cells},
                    stop)) {
                return false;
            }
        } catch (const std::bad_alloc&) {
            return false;
        }

        if (context.cancelled() ||
            stop.stop_requested() ||
            !pending.environment.valid(lighting)) {
            return false;
        }

        std::size_t checked = 0;
        for (const auto& cell : pending.cells) {
            if ((checked++ & 1023U) == 0U &&
                (context.cancelled() || stop.stop_requested())) {
                return false;
            }

            if (!cell.valid(lighting)) {
                return false;
            }

            if (!use_weather && cell.cloud_attenuation != 0.0f) {
                return false;
            }
        }

        if (context.cancelled() || stop.stop_requested()) {
            return false;
        }

        destination = std::move(pending);
        return true;
    }

    template<LightingProvider Provider>
    [[nodiscard]] static bool wire(
        StageGenerationPipeline& pipeline,
        Provider& provider,
        const TerrainGenerationOutput& terrain,
        const WeatherGenerationOutput& weather,
        WeatherSettings weather_settings,
        LightingSettings lighting,
        LightingGenerationOutput& output,
        StageGenerationResult& result)
    {
        return pipeline.register_layer(
            GenerationLayer::Lighting,
            [&provider,
             &terrain,
             &weather,
             weather_settings,
             lighting,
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
                            GenerationLayer::Lighting,
                            message);
                        return false;
                    };

                try {
                    LightingGenerationOutput pending;

                    if (!generate(
                            provider,
                            context,
                            terrain,
                            weather,
                            weather_settings,
                            lighting,
                            pending,
                            stop)) {
                        return failure("Lighting generation failed.");
                    }

                    result.layers.reserve(result.layers.size() + 1);

                    if (context.cancelled() || stop.stop_requested()) {
                        return failure("Lighting commit cancelled.");
                    }

                    const auto elapsed =
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now() - start);

                    result.layers.push_back({
                        .layer = GenerationLayer::Lighting,
                        .completed = true,
                        .generated_objects =
                            static_cast<std::uint64_t>(pending.cells.size()),
                        .duration = elapsed
                    });

                    output = std::move(pending);
                    return true;
                } catch (const std::bad_alloc&) {
                    return failure("Lighting generation ran out of memory.");
                }
            });
    }
};

} // namespace mtb::stage
