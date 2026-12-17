#include "../Source/Core/frame_history.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <sstream>
#include <vector>

static double reference(std::vector<double> values, double p) {
    if (values.empty() || !std::isfinite(p) || p < 0 || p > 100) return 0;
    std::sort(values.begin(), values.end());
    const auto rank = static_cast<std::size_t>(
        std::ceil(p * static_cast<double>(values.size()) / 100.0));
    return values[rank ? rank - 1 : 0];
}

int main(){
 mtb::FrameHistory h;
 if(h.percentile_ms(95)!=0)return 1;
 h.add(0);h.add(-1);h.add(std::numeric_limits<double>::infinity());h.add(std::numeric_limits<double>::quiet_NaN());
 if(h.size()!=0)return 2;
 for(int i=100;i>=1;--i)h.add(i);
 if(h.percentile_ms(95)!=95||h.percentile_ms(99)!=99||h.percentile_ms(0)!=1||h.percentile_ms(100)!=100)return 3;
 if(h.percentile_ms(-1)!=0||h.percentile_ms(101)!=0||h.percentile_ms(std::numeric_limits<double>::quiet_NaN())!=0)return 4;
 h.reset();
 for(int i=1;i<=300;++i)h.add(i);
 if(h.size()!=240||h.at(0)!=61||h.at(239)!=300)return 5;
 if(h.percentile_ms(95)!=288||h.percentile_ms(99)!=298)return 6;
 auto s=h.stats();
 if(s.min_ms!=61||s.max_ms!=300||s.mean_ms!=180.5)return 7;
 std::ostringstream out;
 if(!h.export_csv(out)||out.str().find("1,61\n")==std::string::npos)return 8;
 h.reset();if(h.size()!=0||h.percentile_ms(99)!=0)return 9;

 // Compare every integral percentile plus fractional and invalid queries
 // with a sorted reference across partial, full and repeatedly wrapped rings.
 std::vector<double> retained;
 std::uint32_t random=0x98765abcU;
 for(unsigned sample=0;sample<1000;++sample){
  if(sample==600){h.reset();retained.clear();}
  random=random*1664525U+1013904223U;
  const double ms=static_cast<double>((random>>24U)%64U+1U)/4.0;
  h.add(ms);retained.push_back(ms);
  if(retained.size()>240)retained.erase(retained.begin());
  if(h.size()!=retained.size())return 10;
  for(unsigned p=0;p<=100;++p){
   if(h.percentile_ms(p)!=reference(retained,p))return 11;
  }
  for(double p:{0.01,12.5,49.999,99.9,std::numeric_limits<double>::infinity()})
   if(h.percentile_ms(p)!=reference(retained,p))return 12;
  // Selecting a percentile must never reorder chronological history.
  for(std::size_t i=0;i<retained.size();++i)if(h.at(i)!=retained[i])return 13;
  if(h.at(retained.size())!=0)return 14;
 }
 // Extreme finite positive values must still be accepted, with a finite mean.
 h.reset();
 h.add(std::numeric_limits<double>::denorm_min());
 h.add(std::numeric_limits<double>::max());
 if(h.percentile_ms(0)!=std::numeric_limits<double>::denorm_min()||
    h.percentile_ms(100)!=std::numeric_limits<double>::max()||
    !std::isfinite(h.stats().mean_ms))return 15;
 h.reset();h.add(7.0);
 if(h.percentile_ms(0)!=7.0||h.percentile_ms(100)!=7.0||h.percentile_ms(50)!=7.0)return 16;
 return 0;
}
