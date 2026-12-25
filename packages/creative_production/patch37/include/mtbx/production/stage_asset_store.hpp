#pragma once
#include "mtbx/production/stage_draw.hpp"
#include "Core/sim_make_asset_catalog.hpp"
#include <filesystem>

namespace mtbx::production {
enum class StoreError : std::uint8_t {
 None, InvalidRecord, NotApproved, InvalidRoot, AlreadyExists, WriteFailed, CatalogRejected,
 InvalidStoredAsset, MemoryBudgetExceeded, SharedMemoryDenied
};

// Use these exact values as the content hash and storage URI in publish_stage.
// An empty hash means the GLB or digest operation was invalid.
[[nodiscard]] std::string stage_glb_hash(const StagedGlb&);
[[nodiscard]] std::string stage_glb_path(std::uint64_t id);

// The digest must come from the reviewed export. No registry mutation if
// any part of the editable stage has changed since that review.
[[nodiscard]] studio::Result publish_editable_stage(const EditableStage&,
 const creative::ArtifactProvenance&,const std::string& reviewed_digest,std::uint64_t asset_id,
 const std::vector<studio::Studio>&,const std::vector<studio::GameProfile>&,studio::SharedAssetRegistry&);

// Host owns exclusive project mutation. Register only after the new file is
// complete. Persist the updated catalog with the existing V9 project writer.
[[nodiscard]] StoreError store_stage_glb(const std::filesystem::path& root,
 const StagedGlb&,const studio::SharedAssetRegistry&,const std::string& stage_id,
 std::uint64_t id,mtb::sim_make::EngineId,mtb::sim_make::AssetCatalog&);

// Explicitly recover a completed asset left behind by an interrupted save.
// Verify against the approved registry, never infer approval from disk.
// Only the supplied catalog changes. No file is created, changed or removed.
[[nodiscard]] StoreError reattach_stage_glb(const std::filesystem::path& root,
 const studio::SharedAssetRegistry&,const std::string& stage_id,std::uint64_t id,
 mtb::sim_make::EngineId,mtb::sim_make::AssetCatalog&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,std::uint64_t max_output_bytes);

// Load only an imported stage at the fixed relative path for this record.
// Digest verification detects corruption. Project metadata must be trusted.
[[nodiscard]] StagedGlb reopen_stage_glb(const std::filesystem::path& root,
 const mtb::sim_make::AssetRecord&,std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,
 std::uint64_t max_output_bytes);

// Archive a trusted project's imported stage, or recover its missing GLB
// from an archive. Both roots must exist and be absolute. The destination
// must be empty at this record's generated path. No catalog or review edits.
// Keep exclusive control of both directory trees during the operation.
[[nodiscard]] StoreError copy_verified_stage_glb(const std::filesystem::path& source_root,
 const std::filesystem::path& destination_root,const mtb::sim_make::AssetRecord&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,std::uint64_t max_output_bytes);

// Check the trusted project record and digest before exposing a stored view.
// The caller owns the project lock. No registry changes or generator calls.
[[nodiscard]] StageDrawResult reopen_stage_draw(const std::filesystem::path& root,
 const mtb::sim_make::AssetRecord&,const creative::Budget&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,std::uint64_t max_output_bytes,
 StagePreviewMode=StagePreviewMode::Exact);
} // namespace mtbx::production
