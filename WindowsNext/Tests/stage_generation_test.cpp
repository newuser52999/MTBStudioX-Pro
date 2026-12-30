#include "../Source/Core/stage_generation.hpp"
#include <cassert>
#include <limits>
int main(){
 using namespace mtb::stage;
 StageGenerationRequest request;request.segments=32;
 InteractiveStage a,b;
 assert(generate_stage(request,a));assert(a.size()==32);
 for(unsigned i=0;i<32;++i){
  const auto* o=a.find(i+1);assert(o&&o->visual.collidable);
  assert(o->visual.bounds.x==i*64&&o->visual.bounds.y==400);
 }
 for(auto preset:{GenerationPreset::Hills,GenerationPreset::Terraces}){
  request.preset=preset;assert(generate_stage(request,a));assert(generate_stage(request,b));
  for(unsigned i=0;i<32;++i){
   auto x=a.find(i+1)->visual.bounds;auto y=b.find(i+1)->visual.bounds;
   assert(x.y==y.y&&x.valid()&&x.height>0&&x.y+x.height==528);
  }
 }
 request.segments=513;assert(!generate_stage(request,a));assert(a.size()==32);
 request.segments=1;request.ground_y=std::numeric_limits<double>::infinity();
 assert(!generate_stage(request,a));assert(a.size()==32);
 // Fractional tile widths must still share exactly the same boundary.
 request.ground_y=400;request.segments=512;request.segment_width=16.1;
 assert(generate_stage(request,a));
 for(unsigned i=1;i<request.segments;++i){
  const auto& left=a.find(i)->visual.bounds;const auto& right=a.find(i+1)->visual.bounds;
  assert(left.x+left.width==right.x&&!left.intersects(right));
 }
}
