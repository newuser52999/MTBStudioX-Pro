#include "../Source/Core/media_timeline_snap_grid.hpp"
#include <cstdint>
#include <limits>
using namespace mtb::sim_make;
int main(){
 MediaTimelineSnapGrid grid;
 if(grid.mode()!=TimelineSnapMode::FixedInterval||grid.interval_ms()!=100U)return 1;
 if(grid.snap(0U)!=0U||grid.snap(49U)!=0U||grid.snap(50U)!=100U||grid.snap(149U)!=100U||grid.snap(150U)!=200U)return 2;
 if(!grid.configure(TimelineSnapMode::Off,100U)||grid.snap(149U)!=149U)return 3;
 if(!grid.configure(TimelineSnapMode::FixedInterval,250U)||grid.snap(374U)!=250U||grid.snap(375U)!=500U)return 4;
 if(grid.configure(TimelineSnapMode::FixedInterval,0U))return 5;
 if(grid.snap_delta(1000U,126)!=1250U||grid.snap_delta(1000U,-126)!=750U)return 6;
 if(grid.snap_delta(10U,-100)!=0U)return 7;
 if(grid.snap_delta((std::numeric_limits<std::uint64_t>::max)()-5U,100)==0U)return 8;
 return 0;
}