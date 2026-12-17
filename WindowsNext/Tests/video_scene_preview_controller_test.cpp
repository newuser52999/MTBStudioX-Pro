#include "../Source/Core/video_scene_preview_controller.hpp"

#include <limits>

int main()
{
    using namespace mtb::media;
    VideoSceneList scenes;
    if (!scenes.add({1,77,1000,2000,0,"Opening",""}) ||
        !scenes.add({2,77,2000,3500,1000,"Dialogue",""}) ||
        !scenes.add({3,88,0,500,2500,"Cutaway",""})) return 1;

    VideoScenePreviewController preview(scenes);
    if (preview.request().valid || preview.select(999)) return 2;
    if (!preview.select(1) || preview.source_position_ms()!=1000) return 3;
    if (!preview.restore(2,2500) || preview.selected_scene_id()!=2 ||
        preview.source_position_ms()!=2500 || preview.restore(2,3500) ||
        preview.selected_scene_id()!=0) return 14;
    if (!preview.select(1) || preview.source_position_ms()!=1000) return 15;

    auto request=preview.request();
    if (!request.valid || request.scene_id!=1 ||
        request.source_video_asset_id!=77 ||
        request.source_position_ms!=1000) return 4;

    if (!preview.seek_source(1500) ||
        preview.seek_source(2000) || preview.seek_source(999)) return 5;
    if (preview.source_position_ms()!=1500) return 6;
    if (!preview.seek_fraction(0.0) || preview.source_position_ms()!=1000 ||
        !preview.seek_fraction(1.0) || preview.source_position_ms()!=1999 ||
        preview.seek_fraction(-0.1) || preview.seek_fraction(1.1) ||
        preview.seek_fraction(std::numeric_limits<double>::quiet_NaN()))
        return 7;

    if (!preview.next_scene() || preview.selected_scene_id()!=2 ||
        preview.source_position_ms()!=2000) return 8;
    if (!preview.seek_source(3000) || !preview.previous_scene() ||
        preview.selected_scene_id()!=1 ||
        preview.source_position_ms()!=1000) return 9;
    if (preview.previous_scene() || !preview.next_scene() ||
        !preview.next_scene() || preview.selected_scene_id()!=3 ||
        preview.next_scene()) return 10;

    // The controller clamps safely if its selected scene is removed externally.
    if (!scenes.remove(3)) return 11;
    request=preview.request();
    if (request.valid || preview.selected_scene_id()!=0 ||
        preview.source_position_ms()!=0) return 12;

    // Preview seeking does not alter persisted scene in/out or timeline values.
    const auto* opening=scenes.find(1);
    if (!opening || opening->source_start_ms!=1000 ||
        opening->source_end_ms!=2000 ||
        opening->timeline_start_ms!=0) return 13;
    return 0;
}
