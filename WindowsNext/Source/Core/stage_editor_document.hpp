#pragma once
#include <filesystem>
#include "hybrid_project_session.hpp"
#include "stage_config.hpp"
// The stage editor keeps its layers (absolute file paths) and camera for as long
// as the project is open, whether or not a preview is showing them. These helpers
// move that state into and out of the project file.
namespace mtb::stage {
inline bool has_layers(const StageConfig& editor){
 for(const auto& layer:editor.layers)if(!layer.path.empty())return true;
 return false;
}
// First slot with no layer, or layers.size() when the stage is full. A layer whose
// image could not be shown still owns its slot.
inline unsigned free_layer_slot(const StageConfig& editor){
 unsigned slot=0;
 while(slot<editor.layers.size()&&!editor.layers[slot].path.empty())++slot;
 return slot;
}
// Call before writing the project (or its autosave) next to project_file.
inline bool store_editor_stage(const StageConfig& editor,double camera_x,double camera_y,double zoom,
 const std::filesystem::path& project_file,sim_make::HybridProjectSession& session){
 auto snapshot=editor;
 snapshot.camera_x=camera_x;snapshot.camera_y=camera_y;snapshot.zoom=zoom;
 StageConfig portable;
 return make_project_relative(snapshot,project_file.parent_path(),portable)&&session.update_stage_config(portable);
}
// Call after project_file, or a backup or autosave beside it, has loaded. When the
// stored paths cannot be resolved they are returned unchanged, so that the next
// save does not discard them, and the function reports false.
inline bool read_project_stage(const sim_make::HybridProjectSession& session,
 const std::filesystem::path& project_file,StageConfig& editor){
 if(resolve_project_paths(session.stage_config(),project_file.parent_path(),editor))return true;
 editor=session.stage_config();
 return false;
}
}
