#pragma once
#include "stage_generation.hpp"
#include "hybrid_project_session.hpp"
#include "stage_play.hpp"

namespace mtb::stage {
// New terrain replaces the previous layout only with explicit permission.
// Checkpoints are reset on replacement because their coordinates may be stale.
inline bool generate_project_stage(sim_make::HybridProjectSession& session,
 const StageGenerationRequest& request,bool replace_existing=false){
 if(!session.open())return false;
 if(!replace_existing&&(session.stage_objects().size()!=0||session.stage_checkpoints().size()!=0))return false;
 InteractiveStage next;
 if(!generate_stage(request,next))return false;
 return session.restore_stage_state(next,StageCheckpointSystem{});
}
// Start a play session from the project's saved terrain, not the demo layout.
inline bool load_project_stage_play(const sim_make::HybridProjectSession& session,StagePlay& play){
 if(!session.open()||session.stage_objects().size()==0)return false;
 return play.load(session.stage_objects(),session.stage_checkpoints());
}
}
