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
enum class PairQueryStatus { Complete, ScratchLimit, OutputLimit, CandidateLimit };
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
 // Batch broadphase for callers needing every unordered intersection once.
 // The caller sizes (not just reserves) both buffers through its shared UMA
 // authority before calling. There is no vector growth or persistent index.
 // On failure count is zero and output contents are unspecified; only a
 // Complete result publishes a valid, lexicographically sorted prefix.
 // The candidate limit bounds narrowphase comparisons, not sorting time.
 // As with overlaps(), the caller must exclude concurrent Scene mutations.
 [[nodiscard]] PairQueryResult overlap_pairs(std::vector<std::size_t>& scratch,
     std::vector<OverlapPair>& output,std::size_t candidate_limit)const{
  std::size_t n=0;
  for(std::size_t i=0;i<objects_.size();++i){
   const auto& o=objects_[i];
   if(!o.collidable||!o.bounds.has_area())continue;
   if(n==scratch.size())return {PairQueryStatus::ScratchLimit,0,0};
   scratch[n++]=i;
  }
  if(n>1)std::sort(scratch.begin(),scratch.begin()+static_cast<std::ptrdiff_t>(n),[this](std::size_t i,std::size_t j){
   const auto& a=objects_[i];const auto& b=objects_[j];
   return a.bounds.x<b.bounds.x||(a.bounds.x==b.bounds.x&&a.id<b.id);
  });
  std::size_t count=0,tested=0;
  for(std::size_t i=0;i<n;++i){
   const auto& a=objects_[scratch[i]];
   const double right=a.bounds.x+a.bounds.width;
   const double bottom=a.bounds.y+a.bounds.height;
   for(std::size_t j=i+1;j<n;++j){
    const auto& b=objects_[scratch[j]];
    if(b.bounds.x>=right)break;
    if(tested==candidate_limit)return {PairQueryStatus::CandidateLimit,0,tested};
    ++tested;
    // Both boxes have valid, positive represented spans by construction,
    // and sorted x endpoints already prove a strict x intersection. Only
    // the y interval remains; avoid repeating full validation per candidate.
    if(!(b.bounds.y<bottom&&a.bounds.y<b.bounds.y+b.bounds.height))continue;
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
