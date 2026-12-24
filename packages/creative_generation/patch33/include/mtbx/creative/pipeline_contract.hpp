#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::creative {
enum class Domain : std::uint8_t { Stage, Character, Asset };
enum class StageKind : std::uint8_t {
 Concept, SourceIngest, Geometry, Topology, UvLayout, Materials, Rigging,
 Skinning, Animation, Terrain, Collision, Navigation, Lighting, Lod,
 Import, Normalize, Validate, Package
};
enum class Gate : std::uint8_t { Pending, Passed, Failed, NeedsApproval };
struct Budget {
 std::uint64_t max_vertices{5'000'000};
 std::uint64_t max_triangles{10'000'000};
 std::uint64_t max_texture_bytes{512ULL*1024ULL*1024ULL};
 std::uint64_t max_memory_bytes{2ULL*1024ULL*1024ULL*1024ULL};
};
struct StageNode {
 std::string id;
 StageKind kind{StageKind::Concept};
 std::vector<std::string> depends_on;
 Gate gate{Gate::Pending};
};
struct PipelineSpec {
 std::string id;
 Domain domain{Domain::Asset};
 std::vector<StageNode> stages;
 Budget budget{};
 bool deterministic_seed_required{true};
 bool production_approval_required{true};
};
struct ArtifactProvenance {
 std::string artifact_id;
 std::string source_ref;
 std::string generator_version;
 std::string seed;
 std::string license_id;
 std::string evidence_ref;
 bool license_approved{false};
 bool validation_passed{false};
 bool production_approved{false};
};
enum class Error : std::uint8_t {
 None, MissingId, EmptyPipeline, DuplicateStageId, MissingDependency,
 DependencyCycle, MissingRequiredStage, InvalidBudget, UnapprovedLicense,
 ValidationFailed, ApprovalRequired
};
struct Validation {
 Error error{Error::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==Error::None; }
};
[[nodiscard]] Validation validate_pipeline(const PipelineSpec&);
[[nodiscard]] Validation validate_artifact(const ArtifactProvenance&,bool require_production_approval);
} // namespace mtbx::creative
