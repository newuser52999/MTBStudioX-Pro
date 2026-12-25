#include "../Source/Core/scene2d.hpp"
#include <limits>
#include <iostream>
#if defined(MTB_SCENE_BENCHMARK)
#include <array>
#include <chrono>
#endif

namespace {
using namespace mtb::scene2d;
bool batch_tests(){
 Scene scene;
 std::vector<std::size_t> scratch;
 std::vector<OverlapPair> out;
 auto r=scene.overlap_pairs(scratch,out,0);
 if(r.status!=PairQueryStatus::Complete||r.count||r.candidates_tested)return false;
 // IDs are not insertion-ordered. Visibility does not disable collision.
 if(!scene.add({9,{0,0,4,4},0.5,false,true})||
    !scene.add({2,{1,1,2,2}})||!scene.add({7,{2,2,2,2}})||
    !scene.add({8,{4,0,2,2}})||!scene.add({5,{0,0,4,4},0.5,true,false})||
    !scene.add({6,{0,0,0,4}})||!scene.add({4,{0x1p53,0,0.5,2}}))return false;
 scratch.resize(3);out.resize(3);
 r=scene.overlap_pairs(scratch,out,100);
 if(r.status!=PairQueryStatus::ScratchLimit||r.count)return false;
 scratch.resize(4);out.resize(2);
 r=scene.overlap_pairs(scratch,out,100);
 if(r.status!=PairQueryStatus::OutputLimit||r.count)return false;
 out.resize(3);
 r=scene.overlap_pairs(scratch,out,2);
 if(r.status!=PairQueryStatus::CandidateLimit||r.count||r.candidates_tested!=2)return false;
 r=scene.overlap_pairs(scratch,out,3);
 const std::vector<OverlapPair> expected{{2,7},{2,9},{7,9}};
 if(r.status!=PairQueryStatus::Complete||r.count!=3||r.candidates_tested!=3||out!=expected)return false;
 if(!scene.remove(2))return false;
 r=scene.overlap_pairs(scratch,out,1);
 if(r.status!=PairQueryStatus::Complete||r.count!=1||!(out[0]==OverlapPair{7,9}))return false;

 // Dense scenes must stop on the admitted candidate or output budget.
 Scene dense;
 for(std::uint64_t i=1;i<=64;++i)if(!dense.add({i,{0,0,3,3}}))return false;
 scratch.resize(64);out.resize(10);
 r=dense.overlap_pairs(scratch,out,5);
 if(r.status!=PairQueryStatus::CandidateLimit||r.count||r.candidates_tested!=5)return false;
 r=dense.overlap_pairs(scratch,out,100);
 if(r.status!=PairQueryStatus::OutputLimit||r.count||r.candidates_tested!=11)return false;
 out.clear();
 r=dense.overlap_pairs(scratch,out,100);
 if(r.status!=PairQueryStatus::OutputLimit||r.count||r.candidates_tested!=1)return false;

 // Independent integer-cell oracle over fixed-seed randomized scenes.
 std::uint64_t state=0x9e3779b97f4a7c15ULL;
 const auto next=[&](){state=state*6364136223846793005ULL+1442695040888963407ULL;return state>>32;};
 constexpr std::size_t n=64;
 scratch.resize(n);out.resize(n*(n-1)/2);
 const auto scratch_capacity=scratch.capacity(),output_capacity=out.capacity();
 const auto* scratch_data=scratch.data();const auto* output_data=out.data();
 std::size_t compared=0;
 for(int trial=0;trial<200;++trial){
  Scene s;
  struct CellRect{int x,y,w,h;std::uint64_t id;bool collidable;};
  std::vector<CellRect> cells;
  for(std::size_t i=0;i<n;++i){
   const CellRect c{static_cast<int>(next()%21)-10,static_cast<int>(next()%21)-10,
    static_cast<int>(next()%6),static_cast<int>(next()%6),static_cast<std::uint64_t>(n-i),next()%5!=0};
   cells.push_back(c);
   if(!s.add({c.id,{double(c.x),double(c.y),double(c.w),double(c.h)},0.5,next()%2!=0,c.collidable}))return false;
  }
  std::vector<OverlapPair> oracle;
  for(std::size_t i=0;i<n;++i)for(std::size_t j=i+1;j<n;++j){
   const auto& a=cells[i];const auto& b=cells[j];
   bool hit=false;
   if(a.collidable&&b.collidable)for(int x=a.x;x<a.x+a.w;++x)for(int y=a.y;y<a.y+a.h;++y)
    if(x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h)hit=true;
   if(hit)oracle.push_back({(std::min)(a.id,b.id),(std::max)(a.id,b.id)});
   ++compared;
  }
  std::sort(oracle.begin(),oracle.end());
  r=s.overlap_pairs(scratch,out,n*(n-1)/2);
  if(r.status!=PairQueryStatus::Complete||r.count!=oracle.size()||
     !std::equal(oracle.begin(),oracle.end(),out.begin()))return false;
  // Check every previous single-object query agrees with the batch result.
  for(const auto& a:cells){
   auto hits=s.overlaps(a.id);std::sort(hits.begin(),hits.end());
   std::vector<std::uint64_t> expected_hits;
   for(const auto& p:oracle){if(p.first==a.id)expected_hits.push_back(p.second);else if(p.second==a.id)expected_hits.push_back(p.first);}
   std::sort(expected_hits.begin(),expected_hits.end());
   if(hits!=expected_hits)return false;
  }
 }
 // Exercise the optimized y predicate against the existing full predicate
 // at subnormal, ordinary and extremely large finite coordinates.
 std::size_t extreme_compared=0;
 for(int exponent:{-1074,-1022,-120,-1,0,52,53,100,512,1018}){
  for(int trial=0;trial<12;++trial){
   Scene s;
   std::vector<Object> objects;
   const double anchor=std::ldexp((trial%2==0)?1.0:-1.0,exponent);
   const double step=std::nextafter(anchor,std::numeric_limits<double>::infinity())-anchor;
   for(std::size_t i=0;i<n;++i){
    const double x=anchor+step*double(next()%16),y=anchor+step*double(next()%16);
    const double w=step*double(next()%24)*0.25,h=step*double(next()%24)*0.25;
    const Object o{static_cast<std::uint64_t>(i+1),{x,y,w,h}};
    if(!s.add(o))return false;
    objects.push_back(o);
   }
   std::vector<OverlapPair> oracle;
   for(std::size_t i=0;i<n;++i)for(std::size_t j=i+1;j<n;++j){
    if(objects[i].bounds.intersects(objects[j].bounds))oracle.push_back({objects[i].id,objects[j].id});
    ++extreme_compared;
   }
   r=s.overlap_pairs(scratch,out,n*(n-1)/2);
   if(r.status!=PairQueryStatus::Complete||r.count!=oracle.size()||
      !std::equal(oracle.begin(),oracle.end(),out.begin()))return false;
  }
 }
 if(scratch.capacity()!=scratch_capacity||out.capacity()!=output_capacity||scratch.data()!=scratch_data||out.data()!=output_data)return false;
 std::cout<<"Batch query: "<<compared<<" independent cell comparisons, 12800 single-query comparisons, "
          <<extreme_compared<<" extreme-coordinate predicate comparisons, limits and buffer reuse PASS\n";
 return true;
}
bool axis_tests(){
 constexpr std::size_t n=64;
 std::vector<std::size_t> scratch(n);
 std::vector<OverlapPair> out(n*(n-1)/2);
 // A vertically sparse scene should not exhaust a budget on its dense X
 // projections. Mirror the geometry to ensure both orientations work.
 for(bool vertical:{false,true}){
  Scene spaced,chain;
  for(std::size_t i=0;i<n;++i){
   const auto id=static_cast<std::uint64_t>(n-i);
   const double v=double(i);
   const Bounds a=vertical?Bounds{0,v*3,2,2}:Bounds{v*3,0,2,2};
   const Bounds b=vertical?Bounds{0,v,2,2}:Bounds{v,0,2,2};
   if(!spaced.add({id,a})||!chain.add({id,b}))return false;
  }
  const auto dense_axis=vertical?SweepAxis::X:SweepAxis::Y;
  const auto sparse_axis=vertical?SweepAxis::Y:SweepAxis::X;
  auto r=spaced.overlap_pairs(scratch,out,0);
  if(r.status!=PairQueryStatus::Complete||r.count||r.candidates_tested)return false;
  r=spaced.overlap_pairs_on_axis(scratch,out,0,dense_axis);
  if(r.status!=PairQueryStatus::CandidateLimit||r.count||r.candidates_tested)return false;
  r=chain.overlap_pairs(scratch,out,n-1);
  if(r.status!=PairQueryStatus::Complete||r.count!=n-1||r.candidates_tested!=n-1)return false;
  for(std::size_t i=0;i<n-1;++i)if(!(out[i]==OverlapPair{i+1,i+2}))return false;
  r=chain.overlap_pairs(scratch,out,n-2);
  if(r.status!=PairQueryStatus::CandidateLimit||r.count||r.candidates_tested!=n-2)return false;
  r=chain.overlap_pairs_on_axis(scratch,out,n*(n-1)/2,dense_axis);
  if(r.status!=PairQueryStatus::Complete||r.count!=n-1||r.candidates_tested!=n*(n-1)/2)return false;
  r=chain.overlap_pairs_on_axis(scratch,out,n-1,sparse_axis);
  if(r.status!=PairQueryStatus::Complete||r.count!=n-1||r.candidates_tested!=n-1)return false;
  out.resize(n-2);
  r=chain.overlap_pairs(scratch,out,n-1);
  if(r.status!=PairQueryStatus::OutputLimit||r.count||r.candidates_tested!=n-1)return false;
  out.resize(n*(n-1)/2);
  r=chain.overlap_pairs_on_axis(scratch,out,n,static_cast<SweepAxis>(99));
  if(r.status!=PairQueryStatus::InvalidAxis||r.count||r.candidates_tested)return false;
 }
 // Exact projection counts and pair identities against a separate integer
 // cell oracle, with mixed sizes, ties, visibility, and collidability.
 std::uint64_t state=0x7f4a7c159e3779b9ULL;
 const auto next=[&](){state=state*6364136223846793005ULL+1442695040888963407ULL;return state>>32;};
 std::size_t compared=0;
 for(int trial=0;trial<160;++trial){
  struct Rect{int x,y,w,h;bool collidable;};
  std::vector<Rect> rects;
  Scene scene,reverse;
  for(std::size_t i=0;i<n;++i){
   const Rect b{static_cast<int>(next()%31)-15,static_cast<int>(next()%31)-15,
    static_cast<int>(next()%9),static_cast<int>(next()%9),next()%7!=0};
   rects.push_back(b);
   if(!scene.add({i+1,{double(b.x),double(b.y),double(b.w),double(b.h)},0.5,next()%2!=0,b.collidable}))return false;
  }
  for(std::size_t i=n;i>0;--i){
   const auto& b=rects[i-1];
   if(!reverse.add({i,{double(b.x),double(b.y),double(b.w),double(b.h)},0.5,true,b.collidable}))return false;
  }
  std::size_t cx=0,cy=0;
  std::vector<OverlapPair> oracle;
  for(std::size_t i=0;i<n;++i)for(std::size_t j=i+1;j<n;++j){
   ++compared;
   const auto& a=rects[i];const auto& b=rects[j];
   if(!a.collidable||!b.collidable||!a.w||!a.h||!b.w||!b.h)continue;
   bool x=false,y=false;
   for(int k=a.x;k<a.x+a.w;++k)if(k>=b.x&&k<b.x+b.w)x=true;
   for(int k=a.y;k<a.y+a.h;++k)if(k>=b.y&&k<b.y+b.h)y=true;
   if(x)++cx;
   if(y)++cy;
   if(x&&y)oracle.push_back({i+1,j+1});
  }
  const auto minimum=(std::min)(cx,cy);
  for(const auto axis:{SweepAxis::X,SweepAxis::Y,SweepAxis::Adaptive}){
   const auto expected=axis==SweepAxis::X?cx:axis==SweepAxis::Y?cy:minimum;
   const auto r=scene.overlap_pairs_on_axis(scratch,out,expected,axis);
   if(r.status!=PairQueryStatus::Complete||r.candidates_tested!=expected||r.count!=oracle.size()||
      !std::equal(oracle.begin(),oracle.end(),out.begin()))return false;
  }
  const auto r=reverse.overlap_pairs(scratch,out,minimum);
  if(r.status!=PairQueryStatus::Complete||r.count!=oracle.size()||r.candidates_tested!=minimum||
     !std::equal(oracle.begin(),oracle.end(),out.begin()))return false;
 }
 std::cout<<"Axis selection: "<<compared<<" independent projection comparisons, 640 exact query/ordering checks, limits PASS\n";
 return true;
}
#if defined(MTB_SCENE_BENCHMARK)
bool axis_benchmark(){
 using Clock=std::chrono::steady_clock;
 constexpr std::size_t n=8000;
 for(bool vertical:{false,true}){
  Scene s;
  for(std::size_t i=0;i<n;++i){
   const Bounds b=vertical?Bounds{0,double(i),2,2}:Bounds{double(i%100)*3,double(i/100)*3,4,4};
   if(!s.add({i+1,b}))return false;
  }
  std::vector<std::size_t> scratch(n);
  std::vector<OverlapPair> fixed(n*4),adaptive(n*4);
  std::array<double,5> fixed_ms{},adaptive_ms{};
  std::size_t pairs=0,x_candidates=0,adaptive_candidates=0;
  for(std::size_t k=0;k<fixed_ms.size();++k){
   const auto start=Clock::now();
   const auto x=s.overlap_pairs_on_axis(scratch,fixed,n*(n-1)/2,SweepAxis::X);
   const auto middle=Clock::now();
   const auto a=s.overlap_pairs(scratch,adaptive,n*(n-1)/2);
   const auto finish=Clock::now();
   if(x.status!=PairQueryStatus::Complete||a.status!=PairQueryStatus::Complete||x.count!=a.count||
      !std::equal(fixed.begin(),fixed.begin()+static_cast<std::ptrdiff_t>(x.count),adaptive.begin()))return false;
   pairs=x.count;x_candidates=x.candidates_tested;adaptive_candidates=a.candidates_tested;
   fixed_ms[k]=std::chrono::duration<double,std::milli>(middle-start).count();
   adaptive_ms[k]=std::chrono::duration<double,std::milli>(finish-middle).count();
  }
  std::sort(fixed_ms.begin(),fixed_ms.end());std::sort(adaptive_ms.begin(),adaptive_ms.end());
  std::cout<<"Axis benchmark: "<<(vertical?"vertical chain":"regular grid")<<" objects="<<n<<" pairs="<<pairs
           <<" fixed X candidates="<<x_candidates<<" adaptive candidates="<<adaptive_candidates
           <<" fixed X median ms="<<fixed_ms[2]<<" adaptive median ms="<<adaptive_ms[2]<<'\n';
 }
 return true;
}
bool benchmark(){
 using Clock=std::chrono::steady_clock;
 constexpr std::size_t n=8000;
 Scene s;
 std::vector<Object> objects;
 objects.reserve(n);
 for(std::size_t i=0;i<n;++i){
  const Object o{static_cast<std::uint64_t>(i+1),{double(i%100)*3,double(i/100)*3,4,4}};
  if(!s.add(o))return false;
  objects.push_back(o);
 }
 std::vector<std::size_t> scratch(n);
 std::vector<OverlapPair> brute(n*4),batch(n*4);
 std::array<double,5> brute_ms{},batch_ms{};
 std::size_t pairs=0,candidates=0;
 for(std::size_t k=0;k<brute_ms.size();++k){
  std::size_t count=0;
  const auto start=Clock::now();
  for(std::size_t i=0;i<n;++i)for(std::size_t j=i+1;j<n;++j)
   if(objects[i].bounds.intersects(objects[j].bounds)){
    if(count==brute.size())return false;
    brute[count++]={objects[i].id,objects[j].id};
   }
  const auto middle=Clock::now();
  const auto r=s.overlap_pairs(scratch,batch,n*(n-1)/2);
  const auto finish=Clock::now();
  if(r.status!=PairQueryStatus::Complete||r.count!=count||
     !std::equal(brute.begin(),brute.begin()+static_cast<std::ptrdiff_t>(count),batch.begin()))return false;
  pairs=count;candidates=r.candidates_tested;
  brute_ms[k]=std::chrono::duration<double,std::milli>(middle-start).count();
  batch_ms[k]=std::chrono::duration<double,std::milli>(finish-middle).count();
 }
 std::sort(brute_ms.begin(),brute_ms.end());std::sort(batch_ms.begin(),batch_ms.end());
 std::cout<<"Benchmark: objects="<<n<<" pairs="<<pairs<<" brute candidates="<<n*(n-1)/2
          <<" sweep candidates="<<candidates<<" brute median ms="<<brute_ms[2]
          <<" sweep median ms="<<batch_ms[2]<<'\n';
 return true;
}
#endif
}
int main(){
 using namespace mtb::scene2d;
 Scene s;
 if(!s.add({5,{0,0,10,10},0.8,true,true}))return 1;
 if(!s.add({3,{2,2,4,4},0.2,true,true}))return 2;
 if(!s.add({7,{11,1,2,2},0.1,false,true}))return 3;
 if(!s.add({9,{0,0,10,10},0.9,true,false}))return 4;
 if(s.add({3,{1,1,1,1},0.2,true,true})||s.add({0,{1,1,1,1},0.2,true,true}))return 5;
 if(s.add({10,{0,0,-1,1},0.2,true,true})||s.add({11,{0,0,1,1},1.1,true,true}))return 6;
 auto order=s.draw_order();
 if(order.size()!=3||order[0]!=3||order[1]!=5||order[2]!=9)return 7;
 auto hits=s.overlaps(5);
 if(hits.size()!=1||hits[0]!=3)return 8;
 if(!s.remove(3)||s.remove(3)||s.size()!=3||!s.overlaps(5).empty())return 9;
 Bounds boundary{0,0,2,2};
 if(boundary.intersects({2,0,3,3})||!boundary.intersects({1,1,2,2}))return 10;
 if(s.add({99,{0,0,std::numeric_limits<double>::quiet_NaN(),4},0.4,true,true}))return 11;
 // At large origins a positive extent may have no representable span.
 // Keep storage validity, but never treat the collapsed interval as solid.
 const double origin=0x1p53;
 const Bounds enclosing{origin-4,origin-4,12,12};
 const Bounds collapsed_x{origin,origin,0.5,4};
 const Bounds collapsed_y{origin,origin,4,0.5};
 if(!collapsed_x.valid()||!collapsed_y.valid())return 12;
 if(enclosing.intersects(collapsed_x)||collapsed_x.intersects(enclosing))return 13;
 if(enclosing.intersects(collapsed_y)||collapsed_y.intersects(enclosing))return 14;
 const double step=std::nextafter(origin,std::numeric_limits<double>::infinity())-origin;
 if(!enclosing.intersects({origin,origin,step,step}))return 15;
 Scene extreme;
 if(!extreme.add({1,enclosing})||!extreme.add({2,collapsed_x})||
    !extreme.add({3,collapsed_y})||!extreme.add({4,{origin,origin,step,step}}))return 16;
 if(extreme.overlaps(1)!=std::vector<std::uint64_t>{4}||
    !extreme.overlaps(2).empty()||!extreme.overlaps(3).empty()||
    extreme.overlaps(4)!=std::vector<std::uint64_t>{1})return 17;
 std::vector<std::size_t> extreme_scratch(2);
 std::vector<OverlapPair> extreme_pairs(1);
 const auto extreme_batch=extreme.overlap_pairs(extreme_scratch,extreme_pairs,1);
 if(extreme_batch.status!=PairQueryStatus::Complete||extreme_batch.count!=1||
    !(extreme_pairs[0]==OverlapPair{1,4}))return 20;
 // Exhaustive small integer grid oracle: count common unit cells, independently
 // of endpoint comparisons. Include empty rectangles and edge contacts.
 for(int ax=-2;ax<=2;++ax)for(int ay=-2;ay<=2;++ay)
 for(int aw=0;aw<=3;++aw)for(int ah=0;ah<=3;++ah)
 for(int bx=-2;bx<=2;++bx)for(int by=-2;by<=2;++by)
 for(int bw=0;bw<=3;++bw)for(int bh=0;bh<=3;++bh){
  const Bounds a{double(ax),double(ay),double(aw),double(ah)};
  const Bounds b{double(bx),double(by),double(bw),double(bh)};
  bool expected=false;
  for(int i=ax;i<ax+aw;++i)for(int j=ay;j<ay+ah;++j)
   if(i>=bx&&i<bx+bw&&j>=by&&j<by+bh)expected=true;
  if(a.intersects(b)!=expected)return 18;
 }
 if(!batch_tests())return 19;
 if(!axis_tests())return 22;
#if defined(MTB_SCENE_BENCHMARK)
 if(!benchmark()||!axis_benchmark())return 21;
#endif
 return 0;
}
