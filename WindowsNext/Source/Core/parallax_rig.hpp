#pragma once
// Original, offline-first parallax scene configuration for MTBStudioX Pro.
// Reference ideas only. Does not incorporate PortalInk or parallax-maker source.
#include <algorithm>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <vector>
namespace mtb::parallax {
struct Layer {
 std::uint64_t id=0;
 double depth=0;
 double offset_x=0,offset_y=0;
 bool enabled=true;
};
struct Position {double x=0,y=0;};
class Rig {
 std::vector<Layer> layers_;
public:
 bool add(Layer layer){
  if(layer.id==0||!std::isfinite(layer.depth)||layer.depth<0||layer.depth>1||
     !std::isfinite(layer.offset_x)||!std::isfinite(layer.offset_y))return false;
  for(const auto& current:layers_)if(current.id==layer.id)return false;
  layers_.push_back(layer);return true;
 }
 bool remove(std::uint64_t id){
  auto found=std::find_if(layers_.begin(),layers_.end(),[id](const Layer& l){return l.id==id;});
  if(found==layers_.end())return false;
  layers_.erase(found);return true;
 }
 bool move(std::uint64_t id,double x,double y){
  if(!std::isfinite(x)||!std::isfinite(y))return false;
  for(auto& layer:layers_)if(layer.id==id){layer.offset_x=x;layer.offset_y=y;return true;}
  return false;
 }
 bool edit(std::uint64_t id,double depth,double x,double y,bool enabled){
 if(!std::isfinite(depth)||depth<0||depth>1||!std::isfinite(x)||!std::isfinite(y))return false;
 for(auto& layer:layers_)if(layer.id==id){layer={id,depth,x,y,enabled};return true;}return false;
 }
 std::vector<std::uint64_t> draw_order()const{
  std::vector<const Layer*> ordered;
  for(const auto& layer:layers_)if(layer.enabled)ordered.push_back(&layer);
  std::stable_sort(ordered.begin(),ordered.end(),[](const Layer* a,const Layer* b){return a->depth<b->depth;});
  std::vector<std::uint64_t> result;result.reserve(ordered.size());
  for(const auto* layer:ordered)result.push_back(layer->id);
  return result;
 }
 // pivot is the screen point that stays fixed while zooming, such as the
 // centre of the view. The default {0,0} keeps the original top-left anchor:
 // screen = pivot + zoom*(offset - camera*depth - pivot).
 bool project(std::uint64_t id,Position camera,double zoom,Position& result,Position pivot={})const{
  if(!std::isfinite(camera.x)||!std::isfinite(camera.y)||!std::isfinite(zoom)||
     zoom<=0||zoom>100||!std::isfinite(pivot.x)||!std::isfinite(pivot.y))return false;
  for(const auto& layer:layers_)if(layer.id==id&&layer.enabled){
   // Depth 0 = stationary background; depth 1 = foreground camera tracking.
   const Position next={pivot.x+zoom*(layer.offset_x-camera.x*layer.depth-pivot.x),
           pivot.y+zoom*(layer.offset_y-camera.y*layer.depth-pivot.y)};
   if(!std::isfinite(next.x)||!std::isfinite(next.y))return false;
   result=next;return true;
  }
  return false;
 }
 std::size_t size()const{return layers_.size();}
};
}
