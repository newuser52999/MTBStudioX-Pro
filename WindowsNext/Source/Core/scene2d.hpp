#pragma once
// MTBStudioX Pro original, renderer-neutral 2D/2.5D scene objects.
// No FloatEngine/FNA/XNA dependency or third-party assets.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <vector>
namespace mtb::scene2d {
struct Bounds {
 double x=0,y=0,width=0,height=0;
 bool valid()const{return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>=0&&height>=0&&std::isfinite(x+width)&&std::isfinite(y+height);}
 bool has_area()const{return valid()&&x<x+width&&y<y+height;}
 bool intersects(const Bounds& b)const{
  if(!valid()||!b.valid()||width<=0||height<=0||b.width<=0||b.height<=0)return false;
  // Positive stored extents can round back to their origin. Require a
  // strictly positive intersection of the represented endpoint intervals.
  return (std::max)(x,b.x)<(std::min)(x+width,b.x+b.width) &&
         (std::max)(y,b.y)<(std::min)(y+height,b.y+b.height);
 }
};
struct Object {
 std::uint64_t id=0;
 Bounds bounds{};
 double layer=0.5;
 bool visible=true,collidable=true;
};
struct OverlapPair {
 std::uint64_t first=0,second=0;
 bool operator==(const OverlapPair& b)const{return first==b.first&&second==b.second;}
 bool operator<(const OverlapPair& b)const{return first<b.first||(first==b.first&&second<b.second);}
};
enum class PairQueryStatus { Complete, ScratchLimit, OutputLimit, CandidateLimit, InvalidAxis };
enum class SweepAxis { Adaptive, X, Y };
struct PairQueryResult {
 PairQueryStatus status=PairQueryStatus::Complete;
 std::size_t count=0,candidates_tested=0;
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
  if(!active||!active->collidable||!active->bounds.has_area())return result;
  for(const auto& o:objects_)if(o.id!=id&&o.collidable&&active->bounds.intersects(o.bounds))result.push_back(o.id);
  return result;
 }
 // Default to the axis with fewer projected pairs, breaking ties toward X.
 [[nodiscard]] PairQueryResult overlap_pairs(std::vector<std::size_t>& scratch,
     std::vector<OverlapPair>& output,std::size_t candidate_limit)const{
  return overlap_pairs_on_axis(scratch,output,candidate_limit,SweepAxis::Adaptive);
 }
 // Fixed axes avoid the additional adaptive preflight for known workloads.
 // The caller sizes both buffers through its shared UMA authority before
 // calling. No vector growth or persistent index. Only a Complete result
 // publishes a valid, lexicographically sorted prefix; on failure count
 // is zero and output contents are unspecified. The candidate limit bounds
 // cross-axis tests, not the O(n log n) sort and projected-count preflight.
 // As with overlaps(), the caller must exclude concurrent Scene mutations.
 [[nodiscard]] PairQueryResult overlap_pairs_on_axis(std::vector<std::size_t>& scratch,
     std::vector<OverlapPair>& output,std::size_t candidate_limit,SweepAxis axis)const{
  if(axis!=SweepAxis::Adaptive&&axis!=SweepAxis::X&&axis!=SweepAxis::Y)
   return {PairQueryStatus::InvalidAxis,0,0};
  std::size_t n=0;
  for(std::size_t i=0;i<objects_.size();++i){
   const auto& o=objects_[i];
   if(!o.collidable||!o.bounds.has_area())continue;
   if(n==scratch.size())return {PairQueryStatus::ScratchLimit,0,0};
   scratch[n++]=i;
  }
  if(n<2)return {};
  const auto end=scratch.begin()+static_cast<std::ptrdiff_t>(n);
  const auto low=[](const Bounds& b,bool y){return y?b.y:b.x;};
  const auto high=[](const Bounds& b,bool y){return y?b.y+b.height:b.x+b.width;};
  const auto sort_axis=[&](bool y){
   std::sort(scratch.begin(),end,[&](std::size_t i,std::size_t j){
    const auto& a=objects_[i];const auto& b=objects_[j];
    const double av=low(a.bounds,y),bv=low(b.bounds,y);
    return av<bv||(av==bv&&a.id<b.id);
   });
  };
  // Count projected pairs without enumerating them. For each start, binary
  // search the first later start at or beyond its end (edge contact is not
  // overlap). Saturate before addition; a capped Y count cannot beat X.
  const auto projected_count=[&](bool y,std::size_t cap){
   std::size_t total=0;
   for(std::size_t i=0;i+1<n;++i){
    const double upper=high(objects_[scratch[i]].bounds,y);
    const auto first=scratch.begin()+static_cast<std::ptrdiff_t>(i+1);
    const auto last=std::lower_bound(first,end,upper,[&](std::size_t j,double v){
     return low(objects_[j].bounds,y)<v;
    });
    const auto add=static_cast<std::size_t>(last-first);
    if(add>=cap-total)return cap;
    total+=add;
   }
   return total;
  };
  bool sweep_y=axis==SweepAxis::Y;
  sort_axis(sweep_y);
  if(axis==SweepAxis::Adaptive){
   const auto x_count=projected_count(false,(std::numeric_limits<std::size_t>::max)());
   if(x_count==0)return {};
   sort_axis(true);
   const auto y_count=projected_count(true,x_count);
   if(y_count==0)return {};
   if(y_count<x_count)sweep_y=true;
   else sort_axis(false);
  }
  std::size_t count=0,tested=0;
  for(std::size_t i=0;i<n;++i){
   const auto& a=objects_[scratch[i]];
   const double upper=high(a.bounds,sweep_y);
   const double cross_upper=high(a.bounds,!sweep_y);
   for(std::size_t j=i+1;j<n;++j){
    const auto& b=objects_[scratch[j]];
    if(low(b.bounds,sweep_y)>=upper)break;
    if(tested==candidate_limit)return {PairQueryStatus::CandidateLimit,0,tested};
    ++tested;
    // Positive represented spans and the sweep prove overlap on one axis.
    if(!(low(b.bounds,!sweep_y)<cross_upper&&low(a.bounds,!sweep_y)<high(b.bounds,!sweep_y)))continue;
    if(count==output.size())return {PairQueryStatus::OutputLimit,0,tested};
    output[count++]={(std::min)(a.id,b.id),(std::max)(a.id,b.id)};
   }
  }
  if(count>1)std::sort(output.begin(),output.begin()+static_cast<std::ptrdiff_t>(count));
  return {PairQueryStatus::Complete,count,tested};
 }
 std::size_t size()const{return objects_.size();}
};
}
