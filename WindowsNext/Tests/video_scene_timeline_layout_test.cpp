#include "../Source/Core/video_scene_timeline_layout.hpp"

#include <cmath>

int main()
{
    using namespace mtb::media;
    VideoSceneList scenes;
    if (!scenes.add({11,1,0,1000,0,"Scene one",""}) ||
        !scenes.add({12,1,1000,2500,1500,"Scene two",""}) ||
        !scenes.add({13,1,2500,3000,5000,"Scene three",""})) return 1;

    VideoTimelineViewport view;
    view.origin_x = 100.0;
    view.origin_y = 20.0;
    view.pixels_per_second = 100.0;
    view.horizontal_scroll_ms = 500.0;
    view.row_height = 60.0;
    view.row_gap = 10.0;
    const auto rects = VideoSceneTimelineLayout::build(scenes,view);
    if (rects.size()!=3) return 2;
    if (rects[0].scene_id!=11 || rects[0].x!=50.0 ||
        rects[0].width!=100.0 || rects[0].y!=20.0 ||
        rects[1].scene_id!=12 || rects[1].x!=200.0 ||
        rects[1].width!=150.0 || rects[1].y!=90.0 ||
        rects[2].scene_id!=13 || rects[2].x!=550.0 ||
        rects[2].width!=50.0 || rects[2].y!=160.0) return 3;

    if (VideoSceneTimelineLayout::hit_test(rects,75.0,40.0)!=11 ||
        VideoSceneTimelineLayout::hit_test(rects,220.0,110.0)!=12 ||
        VideoSceneTimelineLayout::hit_test(rects,560.0,180.0)!=13 ||
        VideoSceneTimelineLayout::hit_test(rects,500.0,180.0)!=0 ||
        VideoSceneTimelineLayout::hit_test(rects,NAN,20.0)!=0) return 4;

    if (VideoSceneTimelineLayout::time_at_x(200.0,view)!=1500.0 ||
        VideoSceneTimelineLayout::x_at_time(1500,view)!=200.0 ||
        VideoSceneTimelineLayout::time_at_x(-10000.0,view)!=0.0) return 5;

    auto invalid=view;
    invalid.pixels_per_second=0.0;
    if (!VideoSceneTimelineLayout::build(scenes,invalid).empty() ||
        VideoSceneTimelineLayout::time_at_x(100.0,invalid)!=0.0) return 6;
    invalid=view;
    invalid.horizontal_scroll_ms=-1.0;
    if (!VideoSceneTimelineLayout::build(scenes,invalid).empty()) return 7;
    invalid=view;
    invalid.row_height=0.0;
    if (!VideoSceneTimelineLayout::build(scenes,invalid).empty()) return 8;

    return 0;
}
