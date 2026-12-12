#include "../Source/Core/frame_history.hpp"
#include <limits>
#include <sstream>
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
 return 0;
}
