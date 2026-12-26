#pragma once
#include "mtbx/production/stage_uma.hpp"
namespace mtbx::production {
// CPU staging only. Keep the handle alive until the consumer finishes reading.
// The relative asset path, durable write, approval and GPU allocation belong to the host.
struct StagedGlb {
 Status status;
 std::shared_ptr<const std::vector<unsigned char>> bytes;
};
[[nodiscard]] StagedGlb stage_terrain_glb(const StageBundle&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,std::uint64_t max_output_bytes);

// The catalog owns identity, the caller owns budgets. Neither is read from
// recipe metadata. Editing settings requires rebuilding and fresh approval.
struct EditableStage {
 StageBuildSettings settings;
 std::shared_ptr<const StageBundle> bundle;
 StagedGlb glb;
 [[nodiscard]] explicit operator bool() const noexcept {
  return glb.status&&glb.bytes&&bundle;
 }
};
// Check the live recipe, current host budget and canonical GLB together.
// Use restore_editable_stage to regenerate a saved asset before editing.
[[nodiscard]] Status validate_editable_stage(const EditableStage&);
[[nodiscard]] EditableStage build_editable_stage(const StageBuildSettings&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,std::uint64_t max_output_bytes);
// Pass an integrity-checked asset. If the recipe cannot reproduce the mesh,
// the input GLB remains available for ordinary preview.
[[nodiscard]] EditableStage restore_editable_stage(const StagedGlb&,const std::string& stage_id,
 const creative::Budget&,std::shared_ptr<mtb::memory::MtbUmaMemoryManager>);
}
