#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ostream>
#include <locale>
#include <iomanip>
namespace mtb {
class FrameHistory {
 std::array<double,240> values_{};std::size_t next_=0,count_=0;
public:
 void reset(){next_=count_=0;}
 void add(double ms){if(!std::isfinite(ms)||ms<=0)return;values_[next_]=ms;next_=(next_+1)%values_.size();if(count_<values_.size())++count_;}
 std::size_t size()const{return count_;}
 double at(std::size_t i)const{return i<count_?values_[(next_+values_.size()-count_+i)%values_.size()]:0;}
 bool export_csv(std::ostream& out)const{out.imbue(std::locale::classic());out<<"frame,frame_ms\n"<<std::setprecision(10);for(std::size_t i=0;i<count_;++i)out<<i+1<<','<<at(i)<<'\n';return bool(out);}
 // Nearest-rank percentile of the retained positive frame times.
 double percentile_ms(double p)const{
  if(!count_||!std::isfinite(p)||p<0||p>100)return 0;
  std::array<double,240> sorted{};
  for(std::size_t i=0;i<count_;++i)sorted[i]=at(i);
  std::sort(sorted.begin(),sorted.begin()+count_);
  const auto rank=static_cast<std::size_t>(std::ceil(p*count_/100.0));
  return sorted[rank?rank-1:0];
 }
 struct Stats{std::size_t count=0;double min_ms=0,max_ms=0,mean_ms=0;};
 Stats stats()const{Stats s;s.count=count_;if(!count_)return s;s.min_ms=s.max_ms=values_[0];for(std::size_t i=0;i<count_;++i){double v=values_[i];if(v<s.min_ms)s.min_ms=v;if(v>s.max_ms)s.max_ms=v;s.mean_ms+=(v-s.mean_ms)/static_cast<double>(i+1);}return s;}
};
}
