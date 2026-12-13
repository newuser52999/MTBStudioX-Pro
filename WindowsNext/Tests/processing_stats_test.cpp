#include "../Source/Core/processing_stats.hpp"
int main(){
 using namespace mtb;
 ProcessingStats stats;
 if(!stats.add(settings::Compute::CPU,1920,1080,16.0))return 1;
 const auto& cpu=stats.providers[1];
 if(cpu.count!=1||cpu.megapixels<2.07||cpu.megapixels>2.08||cpu.throughput()<=0)return 2;
 if(!stats.add(settings::Compute::GPU,1280,720,8.0))return 3;
 if(stats.providers[2].count!=1||stats.providers[1].count!=1)return 4;
 if(stats.add(settings::Compute::Automatic,10,10,1.0)||
    stats.add(settings::Compute::NPU,0,10,1.0)||
    stats.add(settings::Compute::CPU,10,10,0.0)||
    stats.add(settings::Compute::CPU,10,10,-1.0))return 5;
 if(stats.providers[1].count!=1||stats.providers[0].count!=0)return 6;
 stats.providers[1].count=1000000;
 if(!stats.add(settings::Compute::CPU,10,10,2.0)||stats.providers[1].count!=1)return 7;
 if(stats.providers[1].milliseconds!=2.0||stats.providers[1].megapixels<0.0001)return 8;
 if(stats.providers[3].throughput()!=0.0)return 9;
 return 0;
}
