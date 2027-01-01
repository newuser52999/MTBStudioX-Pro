#pragma once
// Original 64-layer arena ("Ember Gorge") in Stage Studio's own layer format
// (stage::StageConfig, 64 slots), so it stays editable in Stage Studio. Layers
// are authored in a 1920 x 1080 logical space; depth follows Core's parallax
// rule (0 stationary sky, 1 tracks the camera). The fight camera moves at most
// `camera_limit` logical pixels either way, and every layer is wide enough to
// cover the view at both limits (no seams at the edges).
#include "../Core/stage_config.hpp"
#include <QString>

namespace mtb::editor::arena {
constexpr double logical_width=1920,logical_height=1080,camera_limit=480;
constexpr double floor_y=0.82*logical_height; // fighters stand here (as FightView)
// Writes layer-00.png ... layer-63.png into `folder` and fills `out` with them.
bool generate(const QString& folder,stage::StageConfig& out,QString& error);
// Camera x for fighters centred at `mid` (arena units 0..640), clamped.
double camera_for(double mid);
}
