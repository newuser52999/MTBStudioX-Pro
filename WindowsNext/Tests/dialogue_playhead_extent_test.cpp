// The timeline playhead runs to the end of the last dialogue line as well as
// the last clip, so a line placed after every clip can be previewed.
// The clock part runs anywhere; the project session pulls in Windows imaging
// headers, so the session part runs on Windows (smoke CI) only.
#ifdef _WIN32
#include "../Source/Core/hybrid_project_persistence.hpp"
#else
#include "../Source/Core/media_timeline_playback.hpp"
#endif
#include <cassert>
#include <cstdio>
#include <sstream>
#include <string>
using namespace mtb::sim_make;

#ifdef _WIN32
static ProjectSetup setup_named(const char* name){
 ProjectSetup s;s.project_name=name;s.engine=EngineId::Fighting;s.dimension=WorldDimension::TwoD;
 s.physics=mtb::stage::PhysicsProvider::MTBX;return s;
}
#endif
static MediaTimelineClip subtitle(std::uint64_t id,std::uint64_t start,std::uint64_t length){
 return {id,4,0,MediaClipKind::Subtitle,start,0,length,"caption"};
}
#ifdef _WIN32
struct CountingSink:MediaSubtitleSink{
 int shown=0,hidden=0;
 bool show(const MediaSubtitleCue&)override{++shown;return true;}
 void hide(std::uint64_t)noexcept override{++hidden;}
};

#endif

static void clock_alone(){
 AssetCatalog assets;
 MediaTimeline timeline;
 assert(timeline.add(subtitle(1,0,5000),assets));
 MediaTimelinePlayback clock(&timeline);
 assert(clock.duration_ms()==5000&&clock.clips_end_ms()==5000&&clock.tail_ms()==0);

 // A tail before the clip end changes nothing.
 auto revision=clock.seek_revision();
 clock.set_tail_ms(3000);
 assert(clock.duration_ms()==5000&&clock.seek_revision()==revision);

 // A later tail lengthens the timeline but not where clips are appended.
 clock.set_tail_ms(9000);
 assert(clock.duration_ms()==9000&&clock.clips_end_ms()==5000);
 assert(clock.seek(8500)&&clock.previewing()&&clock.active_clips().empty());
 assert(!clock.seek(9001)&&clock.position_ms()==8500);

 // Playing past the clips stops at the tail end.
 assert(clock.seek(4000)&&clock.play());
 clock.advance(2000);
 assert(clock.playing()&&clock.position_ms()==6000);
 clock.advance(10000);
 assert(!clock.playing()&&!clock.previewing()&&clock.position_ms()==9000);

 // Setting the same tail again is not a seek.
 revision=clock.seek_revision();
 clock.set_tail_ms(9000);
 assert(clock.seek_revision()==revision);

 // A shorter tail pulls a playhead past the new end back and stops it.
 assert(clock.seek(8000)&&clock.play());
 revision=clock.seek_revision();
 clock.set_tail_ms(7000);
 assert(clock.position_ms()==7000&&!clock.playing()&&!clock.previewing());
 assert(clock.seek_revision()==revision+1);

 // A shorter tail that still covers the playhead keeps it playing.
 assert(clock.seek(5500)&&clock.play());
 revision=clock.seek_revision();
 clock.set_tail_ms(6000);
 assert(clock.playing()&&clock.position_ms()==5500&&clock.seek_revision()==revision);
 // Shrinking to exactly the playhead stops it there without a seek.
 clock.set_tail_ms(5500);
 assert(!clock.playing()&&!clock.previewing()&&clock.position_ms()==5500&&clock.seek_revision()==revision);

 // Tails are capped at 24 hours, the longest timeline.
 clock.set_tail_ms(~0ull);
 assert(clock.tail_ms()==24ull*60ull*60ull*1000ull);

 // Copies keep the tail; binding another timeline drops it.
 ProjectTimeline project;
 project.clips=timeline;
 project.clock.set_tail_ms(12000);
 ProjectTimeline copy(project);
 assert(copy.clock.duration_ms()==12000&&copy.clock.timeline()==&copy.clips);
 ProjectTimeline moved(std::move(copy));
 assert(moved.clock.duration_ms()==12000&&moved.clock.timeline()==&moved.clips);
 moved.clock.bind(&moved.clips);
 assert(moved.clock.tail_ms()==0&&moved.clock.duration_ms()==5000);
 // A clock with no timeline has no length, whatever the tail.
 MediaTimelinePlayback none;
 none.set_tail_ms(4000);
 assert(none.duration_ms()==0&&!none.play());

 // With no clips at all, a tail alone can be played through.
 MediaTimeline empty;
 MediaTimelinePlayback lines(&empty);
 assert(!lines.play());
 lines.set_tail_ms(2000);
 assert(lines.play()&&lines.active_clips().empty());
 lines.advance(2500);
 assert(!lines.playing()&&lines.position_ms()==2000);
}

#ifdef _WIN32
static void session_follows_dialogue(){
 HybridProjectSession session;
 assert(session.create(setup_named("Lines after clips")));
 assert(session.add_media_clip(subtitle(1,0,5000)));
 assert(session.media_playback().duration_ms()==5000);

 // A line after the last clip lengthens the playhead's range at once.
 assert(session.dialogue().add({1,8000,9000,"After the clips","en",0}));
 auto& clock=session.media_playback();
 assert(clock.duration_ms()==9000&&clock.clips_end_ms()==5000);
 assert(clock.seek(8500)&&clock.previewing());
 assert(session.dialogue().active_subtitles(clock.position_ms()).size()==1);

 // Clips still go on at the end of the last clip, not after the line.
 MediaTimelineClip appended=subtitle(2,clock.clips_end_ms(),1000);
 assert(session.add_media_clip(appended)&&session.media_timeline().find(2)->start_ms==5000);

 // Moving the line later follows on the next access; the sync helpers sync too.
 assert(session.dialogue().update({1,8000,11000,"After the clips","en",0}));
 CountingSink sink;
 assert(session.update_media_subtitles(sink));
 assert(session.media_playback().duration_ms()==11000);

 // Removing the line pulls a playhead left past the clips back to their end.
 assert(session.media_playback().seek(10000)&&session.media_playback().play());
 assert(session.dialogue().remove(1));
 auto& after=session.media_playback();
 assert(after.duration_ms()==6000&&after.position_ms()==6000&&!after.playing());

 // Save and reopen: the reopened project can be previewed up to its last line.
 assert(session.dialogue().add({4,20000,21500,"Much later","en",0}));
 std::stringstream file;
 assert(save_project(file,session));
 HybridProjectSession reopened;
 assert(load_project(file,reopened));
 assert(reopened.media_playback().duration_ms()==21500);
 assert(reopened.media_playback().clips_end_ms()==6000);
 assert(reopened.media_playback().seek(21000));

 // A new project starts with no tail.
 assert(reopened.create(setup_named("Fresh")));
 assert(reopened.media_playback().duration_ms()==0&&!reopened.media_playback().play());

 // Dialogue alone, with no clips: Play runs through the lines.
 assert(reopened.dialogue().add({1,0,1500,"Only a line","en",0}));
 auto& only=reopened.media_playback();
 assert(only.play());
 only.advance(1000);
 assert(only.playing()&&only.position_ms()==1000);
 only.advance(1000);
 assert(!only.playing()&&only.position_ms()==1500);
}

#endif

int main(){
 clock_alone();
#ifdef _WIN32
 session_follows_dialogue();
#endif
 std::puts("dialogue_playhead_extent_test passed");
 return 0;
}
