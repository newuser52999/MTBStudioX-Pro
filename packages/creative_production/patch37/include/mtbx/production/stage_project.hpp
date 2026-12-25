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

namespace detail {
enum class StageFileAction { Create, Reattach };
// Keep the original catalog storage alive through both return paths and
// stack unwinding. The caller holds exclusive access to the session.
template<class Save>
[[nodiscard]] inline bool save_staged_catalog(mtb::sim_make::AssetCatalog& live,
 mtb::sim_make::AssetCatalog& staged,Save save) {
 static_assert(std::is_nothrow_swappable_v<mtb::sim_make::AssetCatalog>);
 std::swap(live,staged);
 try {
  if(save()) return true;
 } catch(...) {
  // The V9 writer can throw after replacement while updating runtime state.
  // Keep the GLB in either case, restore the caller's storage and propagate.
  std::swap(live,staged);
  throw;
 }
 std::swap(live,staged);
 return false;
}

template<class Register>
[[nodiscard]] inline ProjectStageResult commit_stage_record(
 const std::filesystem::path& project,mtb::sim_make::HybridProjectSession& session,
 std::uint64_t id,unsigned backups,StageFileAction action,Register register_asset) {
 namespace fs=std::filesystem;
 if(!session.open()||!project.is_absolute()||backups>20U||
    (project.extension()!=".mtbx"&&project.extension()!=".mtb"))
  return {ProjectStageError::InvalidProject};
 const auto root=project.parent_path();
 const auto target=root/stage_glb_path(id);
 // Browser pages borrow pointers into the live catalog. Inserting and then
 // erasing a row can invalidate those pointers even when the save fails.
 // Stage the metadata separately and keep the original storage for rollback.
 auto staged=session.assets();
 const auto result=register_asset(root,session.setup().engine,staged);
 if(result!=StoreError::None) return {ProjectStageError::AssetRejected,result};
 if(save_staged_catalog(session.assets(),staged,[&] {
  return mtb::sim_make::save_project_file(project,session,backups);
 })) return {};
 std::error_code ec;
 if(action==StageFileAction::Create&&(!fs::remove(target,ec)||ec))
  return {ProjectStageError::CleanupFailed};
 return {ProjectStageError::SaveFailed};
}
} // namespace detail

// Both commands require exclusive ownership. The V9 writer manages project
// replacement and backups. The GLB and the catalog are separate file commits.
// If the writer throws, reopen the primary before attempting another save.
// A completed GLB may need explicit recovery via resume_project_stage.
[[nodiscard]] inline ProjectStageResult save_project_stage(
 const std::filesystem::path& project,mtb::sim_make::HybridProjectSession& session,
 const StagedGlb& glb,const studio::SharedAssetRegistry& registry,
 const std::string& stage_id,std::uint64_t id,unsigned backups=3U) {
 return detail::commit_stage_record(project,session,id,backups,detail::StageFileAction::Create,
  [&](const auto& root,auto engine,auto& staged) {
   return store_stage_glb(root,glb,registry,stage_id,id,engine,staged);
  });
}

// Retry after the GLB reached disk but the catalog did not. Neither a rejected
// asset nor a failed project save may delete a pre-existing file.
[[nodiscard]] inline ProjectStageResult resume_project_stage(
 const std::filesystem::path& project,mtb::sim_make::HybridProjectSession& session,
 const studio::SharedAssetRegistry& registry,const std::string& stage_id,std::uint64_t id,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes,
 unsigned backups=3U) {
 return detail::commit_stage_record(project,session,id,backups,detail::StageFileAction::Reattach,
  [&](const auto& root,auto engine,auto& staged) {
   return reattach_stage_glb(root,registry,stage_id,id,engine,staged,std::move(manager),max_output_bytes);
  });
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

// Explicit recovery for a known revision. A readable project is insufficient:
// an older catalog may lack the requested asset or reuse its numeric ID.
// The caller decides whether to switch sessions or save a recovered copy.
struct RecoveredStage {
 ReopenedStage opened;
 std::filesystem::path source;
 [[nodiscard]] explicit operator bool() const noexcept {
  return opened.project&&opened.glb.status&&opened.glb.bytes&&!source.empty();
 }
};
[[nodiscard]] inline RecoveredStage recover_project_stage(
 const std::filesystem::path& primary,const mtb::sim_make::AssetRecord& expected,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes,
 unsigned backups=3U,bool include_autosave=false) {
 namespace fs=std::filesystem;
 namespace sim=mtb::sim_make;
 const auto invalid=[](const char* why)->RecoveredStage {
  return {{nullptr,{{Error::InvalidBundle,why},{}}},{}};
 };
 if(!primary.is_absolute()||(primary.extension()!=".mtbx"&&primary.extension()!=".mtb")||
    backups>20U||!expected.id||expected.kind!=sim::AssetKind::Stage||
    expected.state!=sim::AssetState::Imported||expected.logical_name.empty()||
    expected.relative_source!=stage_glb_path(expected.id)||expected.content_hash.size()!=71U)
  return invalid("invalid stage recovery request");
 for(const auto& file:sim::collect_project_recovery_candidates(primary,backups,include_autosave)) {
  std::error_code ec;
  if(fs::symlink_status(file,ec).type()!=fs::file_type::regular||ec) continue;
  auto candidate=std::make_unique<sim::HybridProjectSession>();
  if(!sim::load_project_file(file,*candidate)||candidate->setup().engine!=expected.engine) continue;
  const auto* record=candidate->assets().find(expected.id);
  if(!record||record->engine!=expected.engine||record->kind!=expected.kind||
     record->state!=expected.state||record->logical_name!=expected.logical_name||
     record->relative_source!=expected.relative_source||record->content_hash!=expected.content_hash)
   continue;
  // All matching snapshots point to the same physical GLB. No backup can
  // replace missing bytes, cure a digest mismatch or override admission.
  auto glb=reopen_stage_glb(primary.parent_path(),*record,std::move(manager),max_output_bytes);
  if(!glb.status) return {{nullptr,std::move(glb)},{}};
  return {{std::move(candidate),std::move(glb)},file};
 }
 return invalid("no recovery snapshot contains this stage revision");
}
} // namespace mtbx::production
