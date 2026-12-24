#include "../Source/Core/frame_history.hpp"
#include "../Source/Core/gpu_duration.hpp"
#include <limits>
#include <iostream>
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
 const auto top=(std::numeric_limits<std::uint64_t>::max)();
 if(mtb::gpu_duration_us(top-101,top-1,1000000)!=100||
    mtb::gpu_duration_us(0,1000,1000000)!=1000)return 10;
 if(mtb::gpu_duration_us(1,2,0)||mtb::gpu_duration_us(1,1,1000)||
    mtb::gpu_duration_us(2,1,1000)||mtb::gpu_duration_us(1,top,1)||
    mtb::gpu_duration_us(1,3,top))return 11;
 if(!h.presented(1,8,2,false,false)||h.presented(1,12,2,false,false)||
    h.presented(0,9,1,false,false)||h.presented(2,9,1,true,false)||
    h.presented(3,9,1,false,true)||h.size()!=1)return 12;
 if(!h.presented(4,10,-1,false,false)||!h.presented(5,15,4,false,false))return 13;
 if(h.gpu_count()!=2||h.gpu_at(1)!=0||h.gpu_percentile_ms(50)!=2||h.gpu_percentile_ms(95)!=4)return 14;
 std::ostringstream paired;
 if(!h.export_csv(paired,true)||paired.str()!="frame,frame_ms,gpu_ms\n1,8,2\n2,10,\n3,15,4\n")return 15;
 h.reset();
 if(h.gpu_count()||h.gpu_at(0)||h.gpu_percentile_ms(95))return 16;
 for(int i=1;i<=480;++i)h.add(i,i%2?i/2.0:std::numeric_limits<double>::quiet_NaN());
 if(h.size()!=240||h.gpu_count()!=120||h.gpu_at(0)!=120.5||h.gpu_at(239)||h.gpu_at(240))return 17;
 if(h.gpu_percentile_ms(95)!=233.5||h.gpu_percentile_ms(100)!=239.5)return 18;
 for(int i=0;i<240;++i)h.add(3,std::numeric_limits<double>::infinity());
 if(h.gpu_count()||h.gpu_percentile_ms(95)||h.percentile_ms(95)!=3)return 19;
 h.reset();
 if(!h.presented(1,20,7,false,false,{15,2})||h.presented(1,20,5,false,false,{2,1})||
    h.presented(2,20,5,true,false,{2,1})||h.presented(3,20,5,false,true,{2,1}))return 20;
 h.add(5,0,{0,0});
 h.add(4,2,{4,1});
 h.add(3,1,{std::numeric_limits<double>::quiet_NaN(),0});
 h.add(2,1,{-1,1});
 h.add(1,1,{1,0});
 std::ostringstream detail;
 if(!h.export_csv(detail,true,true)||detail.str()!=
    "frame,frame_ms,gpu_ms,present_ms,fence_ms,other_ms\n"
    "1,20,7,15,2,3\n2,5,,0,0,5\n3,4,2,,,\n4,3,1,,,\n5,2,1,,,\n6,1,1,1,0,0\n")return 21;
 for(int i=1;i<=300;++i)h.add(i+2,0,{double(i),1});
 for(int i=0;i<240;++i){
  const auto t=h.stages_at(i);
  if(!t.valid(h.at(i))||t.present_ms!=i+61||t.fence_ms!=1||t.other_ms(h.at(i))!=1)return 22;
 }
 h.reset();
 if(h.stages_at(0).valid(1))return 23;
 h.add(5);
 if(h.stages_at(0).valid(5))return 24;
 std::cout<<"PASS present and fence intervals, overlap with GPU time, missing and zero durations, paired wraparound\n";
 std::cout<<"PASS paired presentation and GPU times, unavailable readings, wraparound, percentiles and CSV\n";
 return 0;
}
