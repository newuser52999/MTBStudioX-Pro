# Stage generator drafts — Claude review (2026-12-15)

Source: `origin/codex/stage-provider-handover` @ 145321c (Codex archived 9 of
26 ChatGPT drafts under `handover/stage-drafts/`, review only). Nothing here
is integrated; no production source or CMake was changed.

## What arrived (9 files, 5,056 lines)
| File | Lines |
| --- | --- |
| `stage_cpu_biome_provider.hpp` | 626 |
| `stage_cpu_climate_provider.hpp` | 687 |
| `stage_cpu_vegetation_provider.hpp` | 648 |
| `stage_cpu_water_provider.hpp` | 644 |
| `stage_lighting_adapter.hpp` | 537 |
| `stage_provider_registry.hpp` | 518 |
| `stage_structure_adapter.hpp` | 526 |
| `stage_vegetation_adapter.hpp` | 464 |
| `stage_weather_adapter.hpp` | 406 |

## Why none of them compiles yet
Every draft includes at least one foundation header that is **not** in the
batch. These 8 are needed before anything can be built (and which drafts need
each):

| Missing header | Needed by |
| --- | --- |
| `stage_generation_context.hpp` | stage_lighting_adapter, stage_provider_registry, stage_structure_adapter, stage_vegetation_adapter, stage_weather_adapter |
| `stage_generation_pipeline.hpp` | stage_lighting_adapter, stage_structure_adapter, stage_vegetation_adapter, stage_weather_adapter |
| `stage_generation_result.hpp` | stage_lighting_adapter, stage_structure_adapter, stage_vegetation_adapter, stage_weather_adapter |
| `stage_terrain_adapter.hpp` | stage_lighting_adapter, stage_structure_adapter, stage_vegetation_adapter, stage_weather_adapter |
| `stage_climate_adapter.hpp` | stage_cpu_climate_provider, stage_weather_adapter |
| `stage_biome_adapter.hpp` | stage_cpu_biome_provider, stage_vegetation_adapter, stage_weather_adapter |
| `stage_water_adapter.hpp` | stage_cpu_water_provider, stage_structure_adapter, stage_vegetation_adapter |
| `stage_asset_database_adapter.hpp` | stage_structure_adapter, stage_vegetation_adapter |

They define about 40 types the drafts use, including `GenerationContext`,
`StageGenerationPipeline`, `StageGenerationResult`, `GenerationLayer`,
`GenerationStatus`, the terrain, climate, biome and water request, output,
settings and cell types, `StageAssetDatabaseAdapter` and
`StageAssetReference`. Claude will not reconstruct them: guessing ChatGPT's
interfaces would create a second, mismatched implementation.

Still missing from the original 20-file list: `stage_generation_context`,
`_pipeline`, `_result`, `stage_terrain_adapter`, `stage_biome_adapter`,
`stage_climate_adapter`, `stage_asset_database_adapter`,
`stage_project_persistence`, `stage_runtime_handoff`, `stage_water_adapter`,
`stage_navigation_adapter`, `stage_generation_coordinator`,
`stage_generation_dependencies`, `stage_memory_budget`,
`stage_generation_tests.cpp` (the 36 tests). From the provider list:
`stage_cpu_terrain_provider`, `_weather_`, `_structure_`, `_asset_`,
`_navigation_`, `_lighting_provider`.

## Confirmed defects (fix before integration)
| Where | Problem | Fix |
| --- | --- | --- |
| `stage_provider_registry.hpp:101` | `(1u << known_layer_count) - 1` is undefined when the count is 32, which the `static_assert(<= 32)` allows | `static_assert(known_layer_count < 32)` or build the mask in 64 bits |
| `stage_provider_registry.hpp:317` (and other locking `noexcept` members) | `clear() noexcept` takes `std::unique_lock`, which can throw `std::system_error`; in `noexcept` that calls `std::terminate` | drop `noexcept` from locking members |
| `stage_cpu_water_provider.hpp:98` | `configure()` stores any settings unchecked | validate (finite, ranges) and return `bool`, keeping old settings on failure |
| `stage_cpu_vegetation_provider.hpp` | never tests `WaterType::Ice`, so plants can be placed on ice | skip cells whose water type is `Ice` |
| `stage_cpu_climate_provider.hpp:216` | only rejects identical `temperature`/`moisture` pointers; partially overlapping spans, and inputs overlapping outputs, pass | reject any overlap of the address ranges |

## Compatibility with the repository
- C++20 features used (`std::span`, `std::stop_token`, concepts, `using enum`)
  are fine: WindowsNext builds as C++20 since 232b757.
- Namespace `mtb::stage` is shared with Core's existing 2D generator
  (`stage_generation.hpp`, `stage_objects.hpp`, …). No type names clash today.
  Keep it that way; the existing `StageGenerationRequest` / `generate_stage`
  stay as they are (handover: preserve the existing 2D generator).
- Existing pieces to connect to rather than duplicate: the asset catalogue
  (`sim_make_asset_catalog.hpp`), project save/recovery
  (`hybrid_project_files.hpp`, `hybrid_project_persistence.hpp`),
  the provider-registry pattern in `integrations/GeometryProviderRegistry`,
  and `HybridProjectSession` as the runtime handoff point.

## Integration plan once the foundation headers arrive
1. Add all drafts under `Source/Core/stage_gen/` (keeps the 2D generator untouched).
2. Fix the five defects above, each as its own commit.
3. Register `stage_generation_tests.cpp` in CMake and the smoke list; build
   with warnings on (`/W4`) in C++20.
4. Run the 36 tests on Windows CI; record real results in MODULE_STATUS.md.
5. Wire the coordinator into the editor's Stage Studio (new "World generator"
   panel) and the result into project save and runtime handoff.
