# Stage Generator archive recovery — 2026-12-15

## Provenance
This clean archive branch is based on `module-integration`. It copies the 13 original draft headers from `codex/stage-provider-handover` and preserves the source README, 2026-12-14 status, and the 2026-12-15 review read from `claude-physics-development`. No Claude branch was modified.

## Archived originals
1. `stage_cpu_asset_provider.hpp`
2. `stage_cpu_biome_provider.hpp`
3. `stage_cpu_climate_provider.hpp`
4. `stage_cpu_navigation_provider.hpp`
5. `stage_cpu_structure_provider.hpp`
6. `stage_cpu_vegetation_provider.hpp`
7. `stage_cpu_water_provider.hpp`
8. `stage_generation_service.hpp`
9. `stage_lighting_adapter.hpp`
10. `stage_provider_registry.hpp`
11. `stage_structure_adapter.hpp`
12. `stage_vegetation_adapter.hpp`
13. `stage_weather_adapter.hpp`

## Missing original dependencies
The review identifies eight required foundations that were not present in the archived source branch or the accessible Library uploads:
- `stage_generation_context.hpp`
- `stage_generation_pipeline.hpp`
- `stage_generation_result.hpp`
- `stage_terrain_adapter.hpp`
- `stage_climate_adapter.hpp`
- `stage_biome_adapter.hpp`
- `stage_water_adapter.hpp`
- `stage_asset_database_adapter.hpp`

Additional missing originals include persistence, runtime handoff, navigation adapter, coordinator, dependencies, memory budget, the 36-test source, and several CPU provider drafts. These are not recreated here.

## Known review defects (not yet changed)
- Provider registry layer-mask shift at a count of 32.
- Locking methods incorrectly marked `noexcept`.
- CPU water provider configuration accepts unchecked settings.
- CPU vegetation provider can place plants on ice.
- CPU climate provider does not reject partially overlapping spans.

## Verification and integration status
No Stage Generator draft was compiled or integrated in this archive task. These are source-preservation commits only. The drafts are not production-ready. Do not add them to the production include path or register tests until the eight original foundations are recovered and the five known defects are fixed in separate commits.

Preserve the existing 2D Stage Generator. Claude retains ownership of stage architecture, editor, CMake and CI.