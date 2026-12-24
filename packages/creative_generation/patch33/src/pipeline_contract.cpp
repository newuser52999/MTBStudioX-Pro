#include "mtbx/creative/pipeline_contract.hpp"
#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>
namespace mtbx::creative {
namespace {
bool has(const PipelineSpec& p,StageKind kind) {
 return std::any_of(p.stages.begin(),p.stages.end(),[&](const StageNode& n){return n.kind==kind;});
}
std::vector<StageKind> required(Domain d) {
 switch(d) {
 case Domain::Stage: return {StageKind::Concept,StageKind::Geometry,StageKind::Materials,
  StageKind::Terrain,StageKind::Collision,StageKind::Navigation,StageKind::Lighting,
  StageKind::Lod,StageKind::Validate};
 case Domain::Character: return {StageKind::Concept,StageKind::Geometry,StageKind::Topology,
  StageKind::UvLayout,StageKind::Materials,StageKind::Rigging,StageKind::Skinning,
  StageKind::Animation,StageKind::Validate};
 case Domain::Asset: return {StageKind::SourceIngest,StageKind::Import,StageKind::Normalize,
  StageKind::Materials,StageKind::Lod,StageKind::Validate,StageKind::Package};
 }
 return {};
}
}
Validation validate_pipeline(const PipelineSpec& p) {
 if(p.id.empty()) return {Error::MissingId,"pipeline id is empty"};
 if(p.stages.empty()) return {Error::EmptyPipeline,"pipeline has no stages"};
 if(p.budget.max_vertices==0||p.budget.max_triangles==0||
    p.budget.max_texture_bytes==0||p.budget.max_memory_bytes==0)
  return {Error::InvalidBudget,"all resource budgets must be non-zero"};
 std::unordered_map<std::string,std::size_t> index;
 for(std::size_t i=0;i<p.stages.size();++i) {
  if(p.stages[i].id.empty()) return {Error::MissingId,"stage id is empty"};
  if(!index.emplace(p.stages[i].id,i).second)
   return {Error::DuplicateStageId,"duplicate stage id: "+p.stages[i].id};
 }
 for(const auto& node:p.stages) {
  for(const auto& dep:node.depends_on) {
   if(index.find(dep)==index.end())
    return {Error::MissingDependency,"missing dependency: "+dep};
   if(dep==node.id) return {Error::DependencyCycle,"stage depends on itself: "+node.id};
  }
 }
 std::vector<std::uint8_t> mark(p.stages.size(),0u);
 std::function<bool(std::size_t)> visit=[&](std::size_t i) {
  if(mark[i]==1u) return false;
  if(mark[i]==2u) return true;
  mark[i]=1u;
  for(const auto& dep:p.stages[i].depends_on)
   if(!visit(index.at(dep))) return false;
  mark[i]=2u; return true;
 };
 for(std::size_t i=0;i<p.stages.size();++i)
  if(!visit(i)) return {Error::DependencyCycle,"dependency graph contains a cycle"};
 for(const auto kind:required(p.domain))
  if(!has(p,kind)) return {Error::MissingRequiredStage,"required domain stage is absent"};
 return {};
}
Validation validate_artifact(const ArtifactProvenance& a,bool require_approval) {
 if(a.artifact_id.empty()||a.generator_version.empty())
  return {Error::MissingId,"artifact id and generator version are required"};
 if(!a.license_approved||a.license_id.empty())
  return {Error::UnapprovedLicense,"artifact licence is missing or not approved"};
 if(!a.validation_passed||a.evidence_ref.empty())
  return {Error::ValidationFailed,"artifact lacks passing validation or evidence reference"};
 if(require_approval&&!a.production_approved)
  return {Error::ApprovalRequired,"production use requires explicit approval"};
 return {};
}
} // namespace mtbx::creative
