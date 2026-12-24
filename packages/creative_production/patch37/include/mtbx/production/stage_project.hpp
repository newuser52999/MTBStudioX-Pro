#pragma once
#include "mtbx/production/stage_asset_store.hpp"
#include "Core/hybrid_project_files.hpp"
#include <type_traits>
#include <utility>

namespace mtbx::production {
enum class ProjectStageError {
 None, InvalidProject, AssetRejected, SaveFailed, CleanupFailed
};
struct ProjectStageResult {
 ProjectStageError error{};
 StoreError store_error{};
 [[nodiscard]] explicit operator bool() const noexcept { return error==ProjectStageError::None; }
};

// Explicit save command, called under the host's exclusive project ownership.
// An ordinary failed project save rolls back the new catalog row and file.
// The existing V9 writer owns project replacement, backups and journal repair.
// This is not a crash-atomic transaction across two separate files.
[[nodiscard]] inline ProjectStageResult save_project_stage(
 const std::filesystem::path& project,mtb::sim_make::HybridProjectSession& session,
 const StagedGlb& glb,const studio::SharedAssetRegistry& registry,
 const std::string& stage_id,std::uint64_t id,unsigned backups=3U) {
 namespace fs=std::filesystem;
 if(!session.open()||!project.is_absolute()||backups>20U||
    (project.extension()!=".mtbx"&&project.extension()!=".mtb"))
  return {ProjectStageError::InvalidProject};
 const auto root=project.parent_path();
 const auto target=root/stage_glb_path(id);
 // Browser pages borrow pointers into the live catalog. Inserting and then
 // erasing a row can invalidate those pointers even when the save fails.
 // Stage the metadata separately and keep the original storage for rollback.
 static_assert(std::is_nothrow_swappable_v<mtb::sim_make::AssetCatalog>);
 auto staged=session.assets();
 const auto result=store_stage_glb(root,glb,registry,stage_id,id,session.setup().engine,staged);
 if(result!=StoreError::None) return {ProjectStageError::AssetRejected,result};
 std::swap(session.assets(),staged);
 if(mtb::sim_make::save_project_file(project,session,backups)) return {};
 std::swap(session.assets(),staged);
 std::error_code ec;
 if(!fs::remove(target,ec)||ec) return {ProjectStageError::CleanupFailed};
 return {ProjectStageError::SaveFailed};
}

// Read into a private candidate. Neither a rejected asset nor a failed project
// load replaces the caller's current session.
struct ReopenedStage {
 std::unique_ptr<mtb::sim_make::HybridProjectSession> project;
 StagedGlb glb;
};
[[nodiscard]] inline ReopenedStage reopen_project_stage(
 const std::filesystem::path& project,std::uint64_t id,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes) {
 auto candidate=std::make_unique<mtb::sim_make::HybridProjectSession>();
 if(!project.is_absolute()||!id||!mtb::sim_make::load_project_file(project,*candidate))
  return {nullptr,{{Error::InvalidBundle,"project could not be opened"},{}}};
 const auto* record=candidate->assets().find(id);
 if(!record||record->engine!=candidate->setup().engine)
  return {nullptr,{{Error::InvalidBundle,"missing stage in project"},{}}};
 auto glb=reopen_stage_glb(project.parent_path(),*record,std::move(manager),max_output_bytes);
 if(!glb.status) return {nullptr,std::move(glb)};
 return {std::move(candidate),std::move(glb)};
}
} // namespace mtbx::production
