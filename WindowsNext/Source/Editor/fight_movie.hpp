#pragma once
// Replay movie from a recorded bout (fighting_replay v3): a full-speed shot
// of the whole bout, then a slow-motion replay of the final K.O., at an exact
// rational frame rate, with a hit-sound track. Encoded through the cinema
// encoder (encode_frames), then verified: every frame decoded and compared
// with the source frame, timestamps without drops or duplicates, and the
// hit sounds against the hit frames.
#include "fight_view.hpp"
#include <QString>
#include <vector>

namespace mtb::editor {
struct FightMovieSettings { int num=24000,den=1001; QSize size{640,360}; double slow=0.25,slow_seconds=1.5; bool audio=true; };
struct FightMovieReport {
 int frames=0,full_frames=0,slow_frames=0,hits=0;
 double duration=0,min_psnr=0,max_audio_offset_ms=0,export_ms=0,verify_ms=0;
 bool timestamps_exact=false,every_frame_decoded=false,audio_in_sync=false;
 QString codec;
 std::vector<QByteArray> frame_hashes; // SHA-256 of each source RGB888 frame
 QString summary()const;
};
// `view` is a FightView with the project's roster; it is driven in playback.
QString export_fight_movie(FightView& view,const fighting::Replay& replay,const QString& output,
                           const FightMovieSettings& settings,FightMovieReport& report);
}
