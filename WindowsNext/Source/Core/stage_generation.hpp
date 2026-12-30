#pragma once
#include "stage_objects.hpp"
namespace mtb::stage {
enum class GenerationPreset { Plains, Hills, Terraces };
struct StageGenerationRequest {
 GenerationPreset preset=GenerationPreset::Plains;
 std::uint32_t seed=1;
 unsigned segments=16;
 double segment_width=64;
 double ground_y=400;
};
// Generates collision-ready 2D terrain, not rendered terrain meshes.
// Coordinates use the existing scene's downward-positive Y convention.
inline bool generate_stage(const StageGenerationRequest& request, InteractiveStage& output){
 if(static_cast<unsigned>(request.preset)>2||request.segments<1||request.segments>512||
 !std::isfinite(request.segment_width)||request.segment_width<16||request.segment_width>512||
 !std::isfinite(request.ground_y)||std::abs(request.ground_y)>100000)return false;
 InteractiveStage next;
 std::uint32_t state=request.seed;
 double offset=0;
 for(unsigned i=0;i<request.segments;++i){
  state=state*1664525u+1013904223u;
  if(i&&request.preset!=GenerationPreset::Plains){
   const double step=request.preset==GenerationPreset::Hills?8:16;
   if(request.preset==GenerationPreset::Hills||i%4==0)
    offset=(std::max)(-64.0,(std::min)(64.0,offset+step*(int((state>>16)%3)-1)));
  }
  InteractiveObject ground;
  ground.visual.id=std::uint64_t(i)+1;
  // Derive both ends from the same grid so fractional widths cannot create
  // tiny overlaps or gaps between adjacent solid objects.
  const double left=double(i)*request.segment_width;
  const double right=double(i+1)*request.segment_width;
  ground.visual.bounds={left,request.ground_y+offset,right-left,128-offset};
  ground.kind=ObjectKind::Static;
  if(!next.add(ground))return false;
 }
 output=std::move(next);return true;
}
}
