// The application's own video path on Windows: WindowsTimelineMediaSource
// (Media Foundation) feeding TimelineViewport with a real MP4, as main.cpp's
// AppMediaSource does, minus only the DX12 draw. timeline_colors.mp4 is 64x64
// and its top half turns from red to green at 500 ms (see fixtures/README.md).
// Windows only; elsewhere it passes without doing anything.
#ifdef _WIN32
#include "../Source/AppShell/windows_timeline_media_source.hpp"
#include "../Source/AppShell/timeline_mp4.hpp"
#include "../Source/Core/hybrid_engine.hpp"
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <filesystem>

namespace {
constexpr std::uint64_t colors_asset=7,missing_asset=8;

struct FixtureSource final:mtb::app::WindowsTimelineMediaSource {
 std::filesystem::path fixture;
 std::filesystem::path video_path(std::uint64_t id)const override{
  if(id==colors_asset)return fixture;
  if(id==missing_asset)return fixture.parent_path()/"no-such-file.mp4";
  return {};
 }
 bool load_image(std::uint64_t,mtb::RgbaImage&)override{return false;}
 // Counts real decoder seeks, to catch the shared-reader tug of war.
 unsigned seeks=0;
 bool seek_video(std::uint64_t id,std::uint64_t ms)override{
  ++seeks;return WindowsTimelineMediaSource::seek_video(id,ms);
 }
};

// The application's AppMediaSource: resolve a project asset to its imported
// copy through timeline_mp4_path, exactly as main.cpp does.
struct ProjectSource final:mtb::app::WindowsTimelineMediaSource {
 const mtb::sim_make::HybridProjectSession* session=nullptr;
 std::filesystem::path project;
 std::filesystem::path video_path(std::uint64_t id)const override{
  const auto* asset=session?session->assets().find(id):nullptr;
  return asset?mtb::app::timeline_mp4_path(*asset,project):std::filesystem::path{};
 }
 bool load_image(std::uint64_t,mtb::RgbaImage&)override{return false;}
};

// Colour of the top half's centre: 'R' red, 'G' green, '?' neither.
char top_colour(const mtb::RgbaImage& frame){
 if(frame.width!=64||frame.height!=64||frame.pixels.size()!=64u*64u*4u)return '?';
 const auto* p=&frame.pixels[(std::size_t(16)*64+32)*4];
 if(p[0]>150&&p[1]<100)return 'R';
 if(p[1]>150&&p[0]<100)return 'G';
 return '?';
}
}

int main(){
 const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 assert(SUCCEEDED(com));
 {
  FixtureSource source;
  source.fixture=std::filesystem::path(__FILE__).parent_path()/"fixtures"/"timeline_colors.mp4";
  assert(std::filesystem::is_regular_file(source.fixture));
  mtb::app::TimelineViewport viewport(&source);

  // A clip whose file is gone, or an unknown asset, is refused.
  assert(!viewport.open({5,missing_asset,0}));
  assert(!viewport.open({6,99,0}));

  // Play from the start: red before 500 ms, green after.
  assert(viewport.open({1,colors_asset,0}));
  assert(viewport.present(1,100));
  assert(viewport.showing_video()&&top_colour(viewport.frame())=='R');
  assert(std::llabs(viewport.drift_ms())<100);
  const auto first=viewport.revision();
  assert(viewport.present(1,735));
  assert(top_colour(viewport.frame())=='G'&&viewport.revision()>first);
  assert(std::llabs(viewport.drift_ms())<100);

  // A backward seek shows red again, a forward seek green.
  assert(viewport.seek(1,200)&&viewport.present(1,200)&&top_colour(viewport.frame())=='R');
  assert(viewport.seek(1,900)&&viewport.present(1,900)&&top_colour(viewport.frame())=='G');
  assert(viewport.seek(1,0)&&viewport.present(1,0)&&top_colour(viewport.frame())=='R');

  // Two clips sharing one file: the lower clip owns the view; the other
  // follows without disturbing it.
  assert(viewport.open({2,colors_asset,0}));
  assert(viewport.present(1,300)&&viewport.present(2,800));
  assert(top_colour(viewport.frame())=='R');
  viewport.close(1);
  assert(viewport.seek(2,800)&&viewport.present(2,800)&&top_colour(viewport.frame())=='G');

  // Overlap and handover with one shared file, as after splitting a clip and
  // moving its second half under the first: clip 3 plays source 0..600,
  // clip 4 plays source 500..1000 starting 100 ms before clip 3 ends. During
  // the overlap the view keeps clip 3's picture without the decoder being
  // pulled back and forth; at the handover clip 4 shows its own frame.
  viewport.close(2);
  assert(!viewport.showing());
  assert(viewport.open({3,colors_asset,0})&&viewport.open({4,colors_asset,500}));
  source.seeks=0;
  for(std::uint64_t t=0;t<600;t+=17){                 // 60 Hz ticks
   assert(viewport.present(3,t));
   if(t>=500)assert(viewport.present(4,500+(t-500)));  // overlap: clip 4 is parked on the shared reader
   assert(top_colour(viewport.frame())==(t<500?'R':'G'));
  }
  assert(source.seeks<=2);                            // before the fix: about two per tick
  viewport.close(3);                                  // handover
  assert(viewport.seek(4,600)&&viewport.present(4,600));
  assert(viewport.showing_video()&&top_colour(viewport.frame())=='G');
  assert(std::llabs(viewport.drift_ms())<100);
  viewport.close(4);

  // Closing the last clip clears the view.
  viewport.close(2);
  assert(!viewport.showing());
 }
 // End to end: import the MP4 into a saved project, then let the project's
 // own timeline clock drive the viewport through media_video_sync, as the
 // application's frame loop does.
 {
  namespace fs=std::filesystem;
  const auto folder=fs::temp_directory_path()/L"mtb video path \u6D4B\u8BD5";
  std::error_code ec;fs::remove_all(folder,ec);fs::create_directories(folder);
  const auto project=folder/"video.mtbx";
  const auto movie=fs::path(__FILE__).parent_path()/"fixtures"/"timeline_colors.mp4";
  {
   mtb::hybrid::HybridEngine engine;
   mtb::sim_make::ProjectSetup setup;setup.project_name="Video path";
   assert(engine.create_project(setup)&&engine.save_project_file(project));
   auto& session=engine.project();
   assert(mtb::app::import_mp4(session,project,movie));
   assert(session.media_timeline().clips().size()==1);
   ProjectSource source;source.session=&session;source.project=project;
   const auto asset=session.assets().records().front().id;
   assert(source.video_path(asset).parent_path()==folder);   // the project's own copy, not the fixture
   mtb::app::TimelineViewport viewport(&source);
   auto& clock=session.media_playback();
   auto step=[&]{return session.media_video_sync().update(clock,viewport);};
   // Paused preview at 100 ms, then play across the 500 ms change.
   assert(clock.seek(100)&&step()&&viewport.showing_video()&&top_colour(viewport.frame())=='R');
   assert(clock.play());
   for(int i=0;i<16;++i){clock.advance(40);assert(step());}        // to 740 ms
   assert(clock.position_ms()==740&&top_colour(viewport.frame())=='G');
   assert(std::llabs(viewport.drift_ms())<100);
   // Seek back while playing: red again.
   assert(clock.seek(250)&&step()&&top_colour(viewport.frame())=='R');
   // Past the end the clip closes and the view clears.
   clock.advance(2000);assert(step());
   assert(!clock.playing()&&!viewport.showing_video());
   viewport.clear();
  }
  fs::remove_all(folder,ec);
 }
 CoUninitialize();
 return 0;
}
#else
int main(){return 0;}
#endif
