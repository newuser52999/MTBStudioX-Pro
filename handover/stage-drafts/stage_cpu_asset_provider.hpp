#pragma once

#include "stage_asset_database_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::stage {

struct CpuAssetEntry {
    std::string asset_id;

    StageAssetType type = StageAssetType::Model;

    double weight = 1.0;

    float minimum_scale = 0.75f;
    float maximum_scale = 1.25f;
    float elevation_offset = 0.0f;

    bool enabled = true;
    bool random_rotation = true;

    [[nodiscard]] bool valid() const noexcept {
        return !asset_id.empty() &&
               asset_id.size() <= 1024U &&

               static_cast<unsigned>(type) <
                   static_cast<unsigned>(
                       StageAssetType::Count) &&

               std::isfinite(weight) &&
               weight > 0.0 &&
               weight <= 1000.0 &&

               std::isfinite(minimum_scale) &&
               std::isfinite(maximum_scale) &&
               minimum_scale > 0.0f &&
               maximum_scale >= minimum_scale &&
               maximum_scale <= 1000.0f &&

               std::isfinite(elevation_offset);
    }
};

struct CpuAssetSettings {
    static constexpr std::size_t maximum_entries =
        4096U;

    double placement_probability = 0.015;
    double density_multiplier = 1.0;

    std::uint32_t placement_spacing = 4;

    std::size_t maximum_instances = 100'000U;

    bool enable_models = true;
    bool enable_particles = true;
    bool enable_audio = true;
    bool enable_animation = true;

    std::vector<CpuAssetEntry> entries;

    [[nodiscard]] bool valid() const noexcept {
        if (!std::isfinite(placement_probability) ||
            placement_probability < 0.0 ||
            placement_probability > 1.0 ||

            !std::isfinite(density_multiplier) ||
            density_multiplier < 0.0 ||
            density_multiplier > 10.0 ||

            placement_spacing == 0U ||
            placement_spacing > 1024U ||

            maximum_instances > 1'000'000U ||

            entries.size() > maximum_entries) {
            return false;
        }

        return std::ranges::all_of(
            entries,
            &CpuAssetEntry::valid);
    }

    [[nodiscard]] constexpr bool enabled(
        StageAssetType type) const noexcept
    {
        using enum StageAssetType;

        switch (type) {
            case Model:
                return enable_models;

            case ParticleEffect:
                return enable_particles;

            case Audio:
                return enable_audio;

            case Animation:
                return enable_animation;

            default:
                return false;
        }
    }
};

class CpuAssetProvider final {
public:
    static constexpr std::uint64_t maximum_cells =
        16'777'216ULL;

    CpuAssetProvider() = default;

    explicit CpuAssetProvider(
        CpuAssetSettings settings) noexcept
        : settings_(std::move(settings))
    {
    }

    // Configure only while generation is idle.
    [[nodiscard]] bool configure(
        CpuAssetSettings settings) noexcept
    {
        if (!settings.valid()) {
            return false;
        }

        settings_ = std::move(settings);
        return true;
    }

    [[nodiscard]] const CpuAssetSettings&
    settings() const noexcept
    {
        return settings_;
    }

    [[nodiscard]] bool generate(
        const StageAssetGenerationRequest& request,
        std::vector<StageAssetReference>& destination,
        std::stop_token stop = {}) const
    {
        if (stop.stop_requested() ||
            !settings_.valid() ||
            !valid_request(request) ||
            !destination.empty()) {
            return false;
        }

        const auto limit = static_cast<std::size_t>(
            (std::min)(
                static_cast<std::uint64_t>(
                    settings_.maximum_instances),
                static_cast<std::uint64_t>(
                    request.settings.maximum_assets)));

        const double probability =
            std::clamp(
                settings_.placement_probability *
                settings_.density_multiplier,
                0.0,
                1.0);

        if (limit == 0U ||
            probability == 0.0 ||
            settings_.entries.empty()) {
            return !stop.stop_requested();
        }

        std::vector<WeightedEntry> catalog;

        if (!prepare_catalog(catalog, stop)) {
            return false;
        }

        if (catalog.empty()) {
            return !stop.stop_requested();
        }

        const double total_weight =
            catalog.back().cumulative_weight;

        const auto spacing =
            settings_.placement_spacing;

        std::vector<StageAssetReference> pending;

        pending.reserve(
            (std::min)(limit, std::size_t{4096}));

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
                        0xC101ULL) >= probability) {
                    continue;
                }

                const double selection =
                    random(
                        request.seed,
                        x, y,
                        0xC102ULL) *
                    total_weight;

                const auto* selected =
                    select_entry(catalog, selection);

                if (selected == nullptr) {
                    return false;
                }

                StageAssetReference asset{};

                if (!create_asset(
                        request,
                        *selected,
                        x, y,
                        asset)) {
                    return false;
                }

                pending.push_back(std::move(asset));

                if (pending.size() >= limit) {
                    if (stop.stop_requested()) {
                        return false;
                    }

                    destination.swap(pending);
                    return true;
                }
            }
        }

        if (stop.stop_requested()) {
            return false;
        }

        destination.swap(pending);
        return true;
    }

private:
    struct WeightedEntry {
        const CpuAssetEntry* entry = nullptr;
        std::string_view asset_type{};
        double cumulative_weight = 0.0;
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
        const StageAssetGenerationRequest& request)
        noexcept
    {
        if (!request.settings.valid() ||
            request.width == 0U ||
            request.height == 0U ||
            request.width > 16'384U ||
            request.height > 16'384U ||

            !std::isfinite(request.cell_size) ||
            request.cell_size <= 0.0f) {
            return false;
        }

        const auto cells =
            static_cast<std::uint64_t>(
                request.width) *
            static_cast<std::uint64_t>(
                request.height);

        const double cell_size =
            static_cast<double>(request.cell_size);

        return cells <= maximum_cells &&

               fits_float(
                   static_cast<double>(request.width) *
                   cell_size) &&

               fits_float(
                   static_cast<double>(request.height) *
                   cell_size);
    }

    [[nodiscard]] bool prepare_catalog(
        std::vector<WeightedEntry>& catalog,
        const std::stop_token& stop) const
    {
        catalog.reserve(settings_.entries.size());

        double cumulative_weight = 0.0;

        std::size_t checked = 0;

        for (const auto& entry : settings_.entries) {

            if ((checked++ & 255U) == 0U &&
                stop.stop_requested()) {
                return false;
            }

            if (!entry.enabled ||
                !settings_.enabled(entry.type)) {
                continue;
            }

            const auto asset_type =
                asset_type_name(entry.type);

            if (asset_type.empty()) {
                return false;
            }

            const double next_weight =
                cumulative_weight + entry.weight;

            if (!std::isfinite(next_weight) ||
                next_weight <= cumulative_weight) {
                return false;
            }

            cumulative_weight = next_weight;

            catalog.push_back({
                .entry = &entry,
                .asset_type = asset_type,
                .cumulative_weight = cumulative_weight
            });
        }

        return !stop.stop_requested();
    }

    [[nodiscard]] static const WeightedEntry*
    select_entry(
        const std::vector<WeightedEntry>& catalog,
        double selection) noexcept
    {
        if (catalog.empty() ||
            !std::isfinite(selection) ||
            selection < 0.0) {
            return nullptr;
        }

        const auto found =
            std::ranges::upper_bound(
                catalog,
                selection,
                {},
                &WeightedEntry::cumulative_weight);

        if (found == catalog.end()) {
            return &catalog.back();
        }

        return &(*found);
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
                mix_seed(
                    seed ^ coordinates ^ salt)));
    }

    [[nodiscard]] static bool create_asset(
        const StageAssetGenerationRequest& request,
        const WeightedEntry& selected,
        std::uint32_t x,
        std::uint32_t y,
        StageAssetReference& output)
    {
        const auto& entry = *selected.entry;

        const double cell =
            static_cast<double>(
                request.cell_size);

        const double jitter_x =
            0.15 +
            random(
                request.seed,
                x, y,
                0xC103ULL) * 0.70;

        const double jitter_z =
            0.15 +
            random(
                request.seed,
                x, y,
                0xC104ULL) * 0.70;

        const double px =
            (static_cast<double>(x) +
             jitter_x) * cell;

        const double pz =
            (static_cast<double>(y) +
             jitter_z) * cell;

        const double py =
            static_cast<double>(
                entry.elevation_offset);

        const double scale =
            std::lerp(
                static_cast<double>(
                    entry.minimum_scale),
                static_cast<double>(
                    entry.maximum_scale),
                random(
                    request.seed,
                    x, y,
                    0xC105ULL));

        const double rotation =
            entry.random_rotation
                ? random(
                    request.seed,
                    x, y,
                    0xC106ULL) * 360.0
                : 0.0;

        if (!fits_float(px) ||
            !fits_float(py) ||
            !fits_float(pz) ||
            !fits_float(scale) ||
            scale <= 0.0) {
            return false;
        }

        output.asset_id = entry.asset_id;
        output.asset_type =
            std::string(selected.asset_type);

        output.position_x =
            static_cast<float>(px);

        output.position_y =
            static_cast<float>(py);

        output.position_z =
            static_cast<float>(pz);

        output.rotation_x = 0.0f;

        output.rotation_y =
            static_cast<float>(rotation);

        if (output.rotation_y >= 360.0f) {
            output.rotation_y = 0.0f;
        }

        output.rotation_z = 0.0f;

        const float uniform_scale =
            static_cast<float>(scale);

        output.scale_x = uniform_scale;
        output.scale_y = uniform_scale;
        output.scale_z = uniform_scale;

        return output.valid();
    }

    CpuAssetSettings settings_{};
};

static_assert(StageAssetProvider<CpuAssetProvider>);

} // namespace mtb::stage
