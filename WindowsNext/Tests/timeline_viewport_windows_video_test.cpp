// The application's own video path on Windows: WindowsTimelineMediaSource
// (Media Foundation) feeding TimelineViewport with a real MP4, as main.cpp's
// AppMediaSource does, minus only the DX12 draw. timeline_colors.mp4 is 64x64
// and its top half turns from red to green at 500 ms (see fixtures/README.md).
// Windows only; elsewhere it passes without doing anything.
#ifdef _WIN32
#include "../Source/AppShell/windows_timeline_media_source.hpp"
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

  // Closing the last clip clears the view.
  viewport.close(2);
  assert(!viewport.showing());
 }
 CoUninitialize();
 return 0;
}
#else
int main(){return 0;}
#endif
