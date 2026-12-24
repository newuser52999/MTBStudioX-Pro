#pragma once
#include "mtbx/creative/pipeline_contract.hpp"
#include "mtbx/procgen/generation.hpp"
#include "mtbx/studio/shared_asset_pipeline.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::production {
struct StageBuildSettings {
 std::string stage_id;
 procgen::TerrainSettings terrain{};
 procgen::ScatterSettings scatter{};
 creative::Budget budget{};
};
struct StageBundle {
 std::string stage_id;
 procgen::Terrain terrain;
 procgen::TerrainMesh terrain_mesh;
 std::vector<procgen::Placement> placements;
 std::uint64_t estimated_memory_bytes{0};
};
enum class Error : std::uint8_t {
 None, MissingStageId, InvalidScatterBounds, TerrainGenerationFailed,
 TerrainMeshFailed, ScatterGenerationFailed, VertexBudgetExceeded,
 TriangleBudgetExceeded, MemoryBudgetExceeded, SizeOverflow,
 InvalidBundle, SharedMemoryDenied
};
struct Status {
 Error error{Error::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==Error::None; }
};
struct StageResult { Status status{}; StageBundle bundle{}; };
struct StagePlan { Status status{}; std::uint64_t payload_bytes{0}; };
[[nodiscard]] StagePlan plan_stage(const StageBuildSettings&);
[[nodiscard]] StageResult prepare_stage(const StageBuildSettings&);
[[nodiscard]] studio::Result validate_stage_bundle(const StageBundle&);
[[nodiscard]] studio::Result publish_stage(const StageBundle&,
 const creative::ArtifactProvenance&,const std::string& content_hash,
 const std::string& storage_uri,const std::vector<studio::Studio>&,
 const std::vector<studio::GameProfile>&,studio::SharedAssetRegistry&);
} // namespace mtbx::production
