#include "mtbx/creative/pipeline_contract.hpp"
#include <iostream>
using namespace mtbx::creative;
static PipelineSpec stage_pipeline() {
 PipelineSpec p{}; p.id="stage-demo"; p.domain=Domain::Stage;
 const StageKind kinds[]={StageKind::Concept,StageKind::Geometry,StageKind::Materials,
  StageKind::Terrain,StageKind::Collision,StageKind::Navigation,StageKind::Lighting,
  StageKind::Lod,StageKind::Validate};
 const char* ids[]={"concept","geometry","materials","terrain","collision","navigation","lighting","lod","validate"};
 for(std::size_t i=0;i<9;++i) {
  StageNode n{}; n.id=ids[i]; n.kind=kinds[i];
  if(i>0) n.depends_on.push_back(ids[i-1]);
  p.stages.push_back(n);
 }
 return p;
}
int main() {
 auto p=stage_pipeline(); if(!validate_pipeline(p)) return 1;
 p.id.clear(); if(validate_pipeline(p).error!=Error::MissingId) return 2;
 p=stage_pipeline(); p.stages.clear(); if(validate_pipeline(p).error!=Error::EmptyPipeline) return 3;
 p=stage_pipeline(); p.stages[1].id="concept";
 if(validate_pipeline(p).error!=Error::DuplicateStageId) return 4;
 p=stage_pipeline(); p.stages[1].depends_on={"not-found"};
 if(validate_pipeline(p).error!=Error::MissingDependency) return 5;
 p=stage_pipeline(); p.stages[0].depends_on={"concept"};
 if(validate_pipeline(p).error!=Error::DependencyCycle) return 6;
 p=stage_pipeline(); p.stages[2].depends_on={"validate"};
 if(validate_pipeline(p).error!=Error::DependencyCycle) return 7;
 p=stage_pipeline(); p.stages.erase(p.stages.begin()+3);
 // The deleted terrain node also leaves collision with a dangling edge.
 if(validate_pipeline(p).error!=Error::MissingDependency) return 17;
 p.stages[3].depends_on={"materials"};
 if(validate_pipeline(p).error!=Error::MissingRequiredStage) return 8;
 p=stage_pipeline(); p.budget.max_vertices=0;
 if(validate_pipeline(p).error!=Error::InvalidBudget) return 9;
 PipelineSpec c{}; c.id="character"; c.domain=Domain::Character;
 const StageKind ck[]={StageKind::Concept,StageKind::Geometry,StageKind::Topology,StageKind::UvLayout,
 StageKind::Materials,StageKind::Rigging,StageKind::Skinning,StageKind::Animation,StageKind::Validate};
 for(std::size_t i=0;i<9;++i) { StageNode n{}; n.id="c"+std::to_string(i); n.kind=ck[i]; c.stages.push_back(n); }
 if(!validate_pipeline(c)) return 10;
 PipelineSpec a{}; a.id="asset"; a.domain=Domain::Asset;
 const StageKind ak[]={StageKind::SourceIngest,StageKind::Import,StageKind::Normalize,
 StageKind::Materials,StageKind::Lod,StageKind::Validate,StageKind::Package};
 for(std::size_t i=0;i<7;++i) { StageNode n{}; n.id="a"+std::to_string(i); n.kind=ak[i]; a.stages.push_back(n); }
 if(!validate_pipeline(a)) return 11;
 ArtifactProvenance art{}; art.artifact_id="hero-001"; art.generator_version="gen-1";
 art.license_id="CC0"; art.license_approved=true; art.validation_passed=true;
 art.evidence_ref="test://evidence";
 if(!validate_artifact(art,false)) return 12;
 if(validate_artifact(art,true).error!=Error::ApprovalRequired) return 13;
 art.production_approved=true; if(!validate_artifact(art,true)) return 14;
 art.license_approved=false; if(validate_artifact(art,false).error!=Error::UnapprovedLicense) return 15;
 art.license_approved=true; art.validation_passed=false;
 if(validate_artifact(art,false).error!=Error::ValidationFailed) return 16;
 std::cout<<"pipeline_contract_tests: 17 checks passed\n"; return 0;
}
