#pragma once
// MTBStudioX Pro original, renderer-neutral 2D/2.5D scene objects.
// No FloatEngine/FNA/XNA dependency or third-party assets.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <vector>
namespace mtb::scene2d {
struct Bounds {
 double x=0,y=0,width=0,height=0;
 bool valid()const{return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>=0&&height>=0&&std::isfinite(x+width)&&std::isfinite(y+height);}
 bool intersects(const Bounds& b)const{
  if(!valid()||!b.valid()||width<=0||height<=0||b.width<=0||b.height<=0)return false;
  // Strict open-edge overlap; recover the rounding residual only when the
  // rounded endpoint equals the other start. FastTwoSum uses the larger
  // magnitude first. valid() has already excluded nonfinite endpoints.
  const auto before_end=[](double start,double extent,double other){
   const double end=start+extent;
   if(other!=end)return other<end;
   const double larger_term=std::abs(start)>=extent?start:extent;
   const double smaller_term=std::abs(start)>=extent?extent:start;
   return smaller_term-(end-larger_term)>0;
  };
  return before_end(x,width,b.x)&&before_end(b.x,b.width,x)&&
         before_end(y,height,b.y)&&before_end(b.y,b.height,y);
 }
};
struct Object {
 std::uint64_t id=0;
 Bounds bounds{};
 double layer=0.5;
 bool visible=true,collidable=true;
};
class Scene {
 std::vector<Object> objects_;
public:
 bool add(const Object& o){
  if(o.id==0||!o.bounds.valid()||!std::isfinite(o.layer)||o.layer<0||o.layer>1||find(o.id))return false;
  objects_.push_back(o);return true;
 }
 const Object* find(std::uint64_t id)const{
  for(const auto& o:objects_)if(o.id==id)return &o;
  return nullptr;
 }
 bool remove(std::uint64_t id){
  auto i=std::find_if(objects_.begin(),objects_.end(),[id](const Object& o){return o.id==id;});
  if(i==objects_.end())return false;
  objects_.erase(i);return true;
 }
 std::vector<std::uint64_t> draw_order()const{
  std::vector<const Object*> sorted;
  for(const auto& o:objects_)if(o.visible)sorted.push_back(&o);
  std::stable_sort(sorted.begin(),sorted.end(),[](const Object* a,const Object* b){return a->layer<b->layer;});
  std::vector<std::uint64_t> result;
  for(const auto* o:sorted)result.push_back(o->id);
  return result;
 }
 std::vector<std::uint64_t> overlaps(std::uint64_t id)const{
  std::vector<std::uint64_t> result;
  const auto* active=find(id);
  if(!active||!active->collidable)return result;
  for(const auto& o:objects_)if(o.id!=id&&o.collidable&&active->bounds.intersects(o.bounds))result.push_back(o.id);
  return result;
 }
 std::size_t size()const{return objects_.size();}
};
}
