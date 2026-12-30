#pragma once
#include "stage_generation.hpp"
#include "hybrid_project_session.hpp"
#include "stage_play.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace mtb::stage {
// Generated terrain starts at tile 1. Fit the spawn horizontally where
// possible; narrow tiles can support a player across multiple surfaces.
inline bool generated_stage_checkpoints(const InteractiveStage& stage,StageCheckpointSystem& output){
 const auto* first=stage.find(1);
 if(!first||!first->enabled||!first->visual.collidable||first->kind!=ObjectKind::Static)return false;
 const auto& bounds=first->visual.bounds;
 const double x=bounds.x+(std::min)(4.0,(std::max)(0.0,bounds.width-StagePlay::player_width));
 double top=bounds.y;
 for(const auto& object:stage.objects()){
  if(!object.enabled||!object.visual.collidable||object.kind!=ObjectKind::Static)continue;
  const auto& b=object.visual.bounds;
  if(b.x<x+StagePlay::player_width&&x<b.x+b.width)top=(std::min)(top,b.y);
 }
 // If rounding puts the feet inside the ground, move up one representable
 // step. Leave exact contacts and the collision rules unchanged.
 double y=top-StagePlay::player_height;
 if(y+StagePlay::player_height>top)
  y=std::nextafter(y,-std::numeric_limits<double>::infinity());
 StageCheckpointSystem points;
 if(!points.add(1,x,y)||!points.activate(1))return false;
 output=std::move(points);
 return true;
}
// New terrain replaces the previous layout only with explicit permission.
// Replace stale checkpoints with a valid start point for the new terrain.
inline bool generate_project_stage(sim_make::HybridProjectSession& session,
 const StageGenerationRequest& request,bool replace_existing=false){
 if(!session.open())return false;
 if(!replace_existing&&(session.stage_objects().size()!=0||session.stage_checkpoints().size()!=0))return false;
 InteractiveStage next;
 StageCheckpointSystem points;
 if(!generate_stage(request,next)||!generated_stage_checkpoints(next,points))return false;
 return session.restore_stage_state(next,points);
}
// Start a play session from the project's saved terrain, not the demo layout.
inline bool load_project_stage_play(const sim_make::HybridProjectSession& session,StagePlay& play){
 if(!session.open()||session.stage_objects().size()==0)return false;
 return play.load(session.stage_objects(),session.stage_checkpoints());
}
}
