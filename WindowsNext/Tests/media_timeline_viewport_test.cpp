#include "../Source/Core/media_timeline_viewport.hpp"
#include <cmath>
#include <limits>
using namespace mtb::sim_make;
int main(){
 MediaTimelineViewport view;
 if(!view.configure(1200.0,100.0,1000U))return 1;
 const auto left=view.time_to_pixel(2000U),right=view.time_to_pixel(5000U);
 if(!left||!right||std::fabs(*left-100.0)>0.001||std::fabs(*right-400.0)>0.001)return 2;
 const auto time=view.pixel_to_time(350.0);
 if(!time||*time!=4500U)return 3;
 MediaTimelineClip clip;clip.id=7;clip.start_ms=2000U;clip.duration_ms=3000U;
 const auto rect=view.clip_rect(clip);
 if(!rect||rect->left!=100.0||rect->right!=400.0)return 4;
 if(view.hit_test(clip,102.0).part!=TimelineHitPart::LeftEdge||
    view.hit_test(clip,398.0).part!=TimelineHitPart::RightEdge||
    view.hit_test(clip,250.0).part!=TimelineHitPart::Body||
    view.hit_test(clip,450.0).part!=TimelineHitPart::None)return 5;
 if(!view.set_zoom(200.0))return 6;
 const auto zoomed=view.time_to_pixel(2000U);if(!zoomed||*zoomed!=200.0)return 7;
 view.scroll_to(3000U);
 if(view.time_to_pixel(2000U).has_value()||view.time_to_pixel(4000U).value_or(-1.0)!=200.0)return 8;
 if(view.pixel_to_time(-1.0)||view.pixel_to_time(std::numeric_limits<double>::infinity()))return 9;
 if(view.set_zoom(0.0)||view.configure(-1.0,100.0,0U))return 10;
 clip.start_ms=(std::numeric_limits<std::uint64_t>::max)()-5U;clip.duration_ms=10U;
 if(view.clip_rect(clip))return 11;
 return 0;
}