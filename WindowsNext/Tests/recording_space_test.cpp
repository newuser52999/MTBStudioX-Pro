// Free-space checks and placement rules shared by the editor's recording
// import and the standalone importer: exact boundaries, a saturated
// shortfall for absurd sizes, the size label switching to GB where MB would
// read 1024, the bounded recheck interval, and append and video targets.
#include "../Source/AppShell/recording_space.hpp"
#include "../Source/AppShell/recording_placement.hpp"
#include <cassert>
#include <cstdint>
#include <string>

using namespace mtb::app;
namespace sm=mtb::sim_make;
static constexpr std::uint64_t mib=1024ull*1024;
static bool has(const std::wstring& text,const wchar_t* part){return text.find(part)!=std::wstring::npos;}

static void space_boundaries(){
 // Exact fit and one byte short, with and without room for the project.
 assert(space_problem(project_reserve+10*mib,10*mib).empty());
 assert(has(space_problem(project_reserve+10*mib-1,10*mib),L"at least 1 MiB more"));
 assert(space_problem(project_reserve,0).empty());
 assert(has(space_problem(project_reserve-1,0),L"at least 1 MiB more"));
 assert(has(space_problem(0,0),L"at least 64 MiB more"));
 assert(has(space_problem(0,1),L"at least 65 MiB more"));
 // Unknown free space is its own message, never a shortfall.
 const auto unknown=space_problem(~std::uintmax_t{0},0);
 assert(has(unknown,L"Could not check free space")&&!has(unknown,L"MiB more"));
}

static void huge_sizes_do_not_wrap(){
 // Before the fix these wrapped: 2^64-1 + 64 MiB - 0 became 64 MiB - 1, a
 // request for 64 MiB, and 2^64-64 MiB + 64 MiB became 0, which turned into
 // an astronomical count only by accident.
 constexpr auto most=~std::uint64_t{0};
 const auto largest=std::to_wstring(1+(most-1)/mib)+L" MiB more";
 assert(has(space_problem(0,most),largest.c_str()));
 assert(has(space_problem(0,most-project_reserve+1),largest.c_str()));
 assert(has(space_problem(project_reserve-1,most),largest.c_str()));
 // Plenty of space but an absurd size: still the full shortfall.
 const auto big=space_problem(project_reserve+4096*mib,most);
 assert(has(big,(std::to_wstring(1+(most-4096*mib-1)/mib)+L" MiB more").c_str()));
 // Largest value that does not saturate.
 assert(has(space_problem(0,most-project_reserve),largest.c_str()));
}

static void size_labels(){
 assert(size_text(0)==L"0 MB");
 assert(size_text(512*mib)==L"512 MB");
 assert(size_text(1023*mib)==L"1023 MB");
 // 1023.6 MiB used to print as "1024 MB".
 assert(size_text(1023*mib+mib*6/10)==L"1.0 GB");
 assert(size_text(1024*mib)==L"1.0 GB");
 assert(size_text(1536*mib)==L"1.5 GB");
 // The message quotes the label.
 assert(has(space_problem(1023*mib+mib*6/10,4096*mib),L"Available space is 1.0 GB."));
}

static void recheck_interval(){
 int queries=0;
 std::uintmax_t free=project_reserve+100*mib;
 RecordingSpace space("unused",[&](const std::filesystem::path& path){
  assert(path==std::filesystem::path("unused"));
  ++queries;return free;
 });
 space.check(50*mib);
 assert(queries==1);
 // Less than 8 MiB written since the last query: no new query.
 space.check(50*mib-(8*mib-1));
 assert(queries==1);
 space.check(50*mib-8*mib);
 assert(queries==2);
 // A larger remaining count always rechecks, and so does zero.
 space.check(60*mib);
 assert(queries==3);
 space.check(0);
 space.check(0);
 assert(queries==5);
 // A drop in free space is reported with the specific message.
 free=project_reserve+mib;
 bool thrown=false;
 try{space.check(20*mib);}
 catch(const RecordingSpaceError& error){
  thrown=has(error.message,L"Not enough free space")&&has(error.message,L"19 MiB more");
 }
 assert(thrown&&queries==6);
 // An unreadable drive reports that it could not check.
 free=~std::uintmax_t{0};
 thrown=false;
 try{space.check(0);}
 catch(const RecordingSpaceError& error){thrown=has(error.message,L"Could not check");}
 assert(thrown);
}

// The movie is a Video asset: on this branch a video clip must point at a
// Video or Animation asset (media_timeline.hpp holds_video).
static void placement(){
 sm::MediaTimeline timeline;
 sm::AssetCatalog assets;
 auto none=recording_placement(timeline);
 assert(none.append_ms==0&&!none.video);
 assert(assets.add({1,sm::EngineId::Fighting,sm::AssetKind::Video,"Movie","Media/movie.mp4","v",sm::AssetState::Imported}));
 assert(assets.add({2,sm::EngineId::Fighting,sm::AssetKind::Audio,"Sound","Media/sound.wav","a",sm::AssetState::Imported}));
 assert(timeline.add({1,1,1,sm::MediaClipKind::Video,0,0,4000,""},assets));
 assert(timeline.add({2,1,1,sm::MediaClipKind::Video,4000,500,3000,""},assets));
 // A later, longer sound moves the append point but is not a video target.
 assert(timeline.add({3,2,2,sm::MediaClipKind::Audio,5000,0,9000,""},assets));
 assert(timeline.add({4,3,0,sm::MediaClipKind::Subtitle,6000,0,1000,"Hi"},assets));
 const auto target=recording_placement(timeline);
 assert(target.append_ms==14000);
 assert(target.video&&target.video->id==2&&target.video->source_in_ms==500);

 constexpr std::uint64_t day=24ull*60*60*1000;
 assert(recording_fits(0,day));
 assert(!recording_fits(0,day+1));
 assert(recording_fits(day-1,1));
 assert(!recording_fits(day,1));
 assert(!recording_fits(10,0));
 assert(!recording_fits(day+1,1));
 assert(!recording_fits(~std::uint64_t{0},~std::uint64_t{0}));
}

int main(){
 space_boundaries();
 huge_sizes_do_not_wrap();
 size_labels();
 recheck_interval();
 placement();
 return 0;
}
