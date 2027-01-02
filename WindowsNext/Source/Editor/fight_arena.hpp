#pragma once
// Original 64-layer arena ("Ember Gorge") in Stage Studio's own layer format
// (stage::StageConfig, 64 slots), so it stays editable in Stage Studio. Layers
// are authored in a 1920 x 1080 logical space; depth follows Core's parallax
// rule (0 stationary sky, 1 tracks the camera).
//
// Camera (review fix: the floor and fighters now move together). The match is
// 640 units wide; the view shows a window of it, `width` units (400..640)
// starting at `left`, zoomed by 640 / width about the floor line. At zoom 1 a
// unit is 3 logical px, so the depth-1 layers move with camera = 3 * left.
// Any layer with x <= 0 and x + its width >= 1920 covers every allowed view:
// zooming in about the floor line only shrinks what has to be covered.
#include "../Core/stage_config.hpp"
#include <QString>

namespace mtb::editor::arena {
constexpr double logical_width=1920,logical_height=1080;
constexpr double min_window=400,arena_units=640,px_per_unit=logical_width/arena_units;
constexpr double camera_max=px_per_unit*(arena_units-min_window); // 720
constexpr double floor_y=0.82*logical_height; // fighters stand here (as FightView)
// Writes layer-00.png ... layer-63.png into `folder` and fills `out` with them.
bool generate(const QString& folder,stage::StageConfig& out,QString& error);
struct View { double left=0,width=arena_units,zoom=1,camera=0; };
// The window for two fighters centred at c1 and c2 (arena units): both fit
// with 80 units to spare where possible, clamped to the arena.
View view_for(double c1,double c2);
// Where an arena x (and the floor) lands in a view of `size` pixels.
double to_view_x(double x,const View& v,double viewWidth);
}
