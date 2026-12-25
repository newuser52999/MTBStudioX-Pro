#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <locale>
#include <iomanip>
namespace mtb {
// Disjoint wall-clock intervals on the editor thread. A call can round
// to zero. Missing or inconsistent intervals are never reported as zero.
struct FrameStages {
 double present_ms=-1,fence_ms=-1;
 bool valid(double frame_ms)const{
  return std::isfinite(frame_ms)&&frame_ms>0&&present_ms>=0&&fence_ms>=0&&
         present_ms+fence_ms<=frame_ms;
 }
 double other_ms(double frame_ms)const{return frame_ms-(present_ms+fence_ms);}
};
// A completion interval includes holds, delays and time in the Windows
// message loop. It is distinct from both editor work and scanout time.
struct FrameCadence {
 double completed_ms=0,ready_ms=0;
 std::uint64_t deferred=0,coalesced=0;
 bool paced=false;
 std::uint32_t submitted=0,displayed=0,refresh=0;
 bool precise=false;
 std::uint64_t skipped=0;
};
class FrameHistory {
 static constexpr std::size_t capacity=240;
 std::array<double,capacity> values_{},gpu_{};
 std::array<FrameStages,capacity> stages_{};
 std::array<FrameCadence,capacity> cadence_{};
 std::array<double,capacity> intervals_{};
 double last_completion_=0;
 std::uint64_t sequence_=0;
 std::size_t next_=0,count_=0;
 std::uint64_t last_revision_=0;
 std::size_t index(std::size_t i)const{return (next_+capacity-count_+i)%capacity;}
 static bool valid(double ms){return ms>0&&std::isfinite(ms);}
 static double percentile(const std::array<double,capacity>& values,std::size_t count,double p){
  if(!count||!std::isfinite(p)||p<0||p>100)return 0;
  std::array<double,capacity> sorted{};
  std::size_t n=0;
  for(std::size_t i=0;i<count;++i)if(valid(values[i]))sorted[n++]=values[i];
  if(!n)return 0;
  std::sort(sorted.begin(),sorted.begin()+n);
  const auto rank=static_cast<std::size_t>(std::ceil(p*n/100.0));
  return sorted[rank?rank-1:0];
 }
public:
 void reset(){next_=count_=0;last_revision_=sequence_=0;last_completion_=0;}
 void add(double ms,double gpu_ms=0,FrameStages stages={},FrameCadence cadence={}){
  if(!valid(ms))return;
  ++sequence_;
  intervals_[next_]=valid(last_completion_)&&valid(cadence.completed_ms)&&cadence.completed_ms>last_completion_
      ?cadence.completed_ms-last_completion_:0;
  last_completion_=cadence.completed_ms;
  cadence_[next_]=cadence;
  values_[next_]=ms;
  stages_[next_]=stages.valid(ms)?stages:FrameStages{};
  gpu_[next_]=valid(gpu_ms)?gpu_ms:0;
  next_=(next_+1)%capacity;
  if(count_<capacity)++count_;
 }
 // A retained tick or a memory-wait clear is not a new rendered sample.
 bool presented(std::uint64_t revision,double ms,double gpu_ms,bool retained,bool waiting,FrameStages stages={},FrameCadence cadence={}){
  if(!revision||revision==last_revision_||retained||waiting||!valid(ms))return false;
  last_revision_=revision;
  add(ms,gpu_ms,stages,cadence);
  return true;
 }
 std::size_t size()const{return count_;}
 double at(std::size_t i)const{return i<count_?values_[index(i)]:0;}
 double gpu_at(std::size_t i)const{return i<count_?gpu_[index(i)]:0;}
 FrameStages stages_at(std::size_t i)const{return i<count_?stages_[index(i)]:FrameStages{};}
 std::size_t gpu_count()const{
  return std::count_if(gpu_.begin(),gpu_.begin()+count_,valid);
 }
 bool export_csv(std::ostream& out,bool include_gpu=false,bool include_stages=false)const{
  if(include_stages)include_gpu=true;
  out.imbue(std::locale::classic());
  out<<"frame,frame_ms"<<(include_gpu?",gpu_ms":"")
     <<(include_stages?",present_ms,fence_ms,other_ms":"")<<'\n'<<std::setprecision(10);
  for(std::size_t i=0;i<count_;++i){
   out<<i+1<<','<<at(i);
   if(include_gpu){
    out<<',';
    if(gpu_at(i)>0)out<<gpu_at(i);
   }
   if(include_stages){
    const auto t=stages_at(i);
    if(t.valid(at(i)))out<<','<<t.present_ms<<','<<t.fence_ms<<','<<t.other_ms(at(i));
    else out<<",,,";
   }
   out<<'\n';
  }
  return bool(out);
 }
 bool export_cadence(std::ostream& out)const{
  out.imbue(std::locale::classic());
  out<<"frame,frame_ms,sequence,interval_ms,ready_ms,paced,deferred,coalesced,last_present,displayed_present,refresh_count,precise,skipped_slots\n"<<std::setprecision(10);
  for(std::size_t i=0;i<count_;++i){
   const auto n=index(i);
   const auto& c=cadence_[n];
   out<<i+1<<','<<at(i)<<','<<sequence_-count_+i+1<<',';
   if(valid(intervals_[n]))out<<intervals_[n];
   out<<',';
   if(c.ready_ms>=0&&std::isfinite(c.ready_ms))out<<c.ready_ms;
   out<<','<<int(c.paced)<<','<<c.deferred<<','<<c.coalesced<<',';
   if(c.submitted)out<<c.submitted;
   out<<',';
   if(c.displayed)out<<c.displayed;
   out<<',';
   if(c.displayed&&c.refresh)out<<c.refresh;
   out<<','<<int(c.precise)<<','<<c.skipped;
   out<<'\n';
  }
  return bool(out);
 }
 // Nearest-rank percentiles exclude unavailable GPU observations.
 double percentile_ms(double p)const{return percentile(values_,count_,p);}
 double gpu_percentile_ms(double p)const{return percentile(gpu_,count_,p);}
 struct Stats{std::size_t count=0;double min_ms=0,max_ms=0,mean_ms=0;};
 Stats stats()const{
  Stats s;
  s.count=count_;
  if(!count_)return s;
  s.min_ms=s.max_ms=values_[0];
  for(std::size_t i=0;i<count_;++i){
   const double v=values_[i];
   if(v<s.min_ms)s.min_ms=v;
   if(v>s.max_ms)s.max_ms=v;
   s.mean_ms+=(v-s.mean_ms)/static_cast<double>(i+1);
  }
  return s;
 }
};
}
