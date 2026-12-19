// Keeping a spoken line in the project (Source/AppShell/dialogue_voice.hpp), Windows only:
// file, asset record and link, all or nothing, and it survives save and load.
#ifdef _WIN32
#include "../Source/AppShell/dialogue_voice.hpp"
#include "../Source/Core/utf8_path.hpp"
#include "../Source/Core/hybrid_engine.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <vector>
namespace fs=std::filesystem;
using namespace mtb;

// A short mono 16-bit WAV, as the Windows voice provider writes.
static std::vector<std::uint8_t> wav(unsigned frames,unsigned rate=22050){
 std::vector<std::uint8_t> out(44+frames*2);
 auto put32=[&](std::size_t at,std::uint32_t v){for(int i=0;i<4;++i)out[at+i]=static_cast<std::uint8_t>(v>>(8*i));};
 auto put16=[&](std::size_t at,std::uint16_t v){out[at]=static_cast<std::uint8_t>(v);out[at+1]=static_cast<std::uint8_t>(v>>8);};
 std::memcpy(out.data(),"RIFF",4);put32(4,static_cast<std::uint32_t>(out.size()-8));std::memcpy(out.data()+8,"WAVEfmt ",8);
 put32(16,16);put16(20,1);put16(22,1);put32(24,rate);put32(28,rate*2);put16(32,2);put16(34,16);
 std::memcpy(out.data()+36,"data",4);put32(40,frames*2);
 for(unsigned i=0;i<frames;++i)put16(44+i*2,static_cast<std::uint16_t>(static_cast<std::int16_t>(8000*std::sin(i*0.05))));
 return out;
}

int main(){
 const auto folder=fs::temp_directory_path()/"mtb dialogue voice test \xC3\xA9";
 std::error_code ec;fs::remove_all(folder,ec);fs::create_directories(folder);
 const auto project=folder/"voices.mtbx";
 std::uint64_t asset=0;std::wstring why;
 const auto speech=wav(22050);
 audio::DialogueCue cue;cue.id=1;cue.start_ms=0;cue.end_ms=2000;cue.text="Hello";cue.locale="en";
 // Everywhere: the helper on a project session.
 {
  sim_make::HybridProjectSession session;
  sim_make::ProjectSetup setup;setup.project_name="Voices";
  assert(session.create(setup)&&session.dialogue().add(cue));
  // Refusals leave nothing behind.
  assert(!app::dialogue_voice::keep(session,{},1,speech,asset,why)&&!why.empty());          // not saved
  assert(!app::dialogue_voice::keep(session,project,9,speech,asset,why));                   // no such line
  assert(!app::dialogue_voice::keep(session,project,1,{1,2,3},asset,why)&&asset==0);        // not a WAV
  assert(session.assets().records().empty()&&session.dialogue().find(1)->voice_asset_id==0);
  assert(!fs::exists(folder/"Assets")||fs::is_empty(folder/"Assets"));
  // Kept: a file under Assets/, an audio asset with the file's hash, a link.
  assert(app::dialogue_voice::keep(session,project,1,speech,asset,why)&&asset!=0);
  const auto* record=session.assets().find(asset);
  assert(record&&record->kind==sim_make::AssetKind::Audio&&record->state==sim_make::AssetState::Imported);
  assert(record->relative_source.rfind("Assets/voice_line_1_",0)==0);
  assert(fs::file_size(folder/mtb::utf8_path(record->relative_source))==speech.size());
  assert(record->content_hash==app::dialogue_voice::fnv1a64_text(speech));
  assert(session.dialogue().find(1)->voice_asset_id==asset);
  // Speaking again adds a new take and relinks; the old file stays.
  std::uint64_t second=0;
  assert(app::dialogue_voice::keep(session,project,1,wav(11025),second,why)&&second!=asset);
  assert(session.dialogue().find(1)->voice_asset_id==second&&session.assets().find(asset));
  // A file already at the next name is never replaced: refused, nothing linked.
  std::uint64_t next=1;while(session.assets().find(next))++next;
  { std::ofstream block(folder/("Assets/voice_line_1_"+std::to_string(next)+".wav"));block<<"x"; }
  std::uint64_t third=0;
  assert(!app::dialogue_voice::keep(session,project,1,speech,third,why)&&third==0);
  assert(session.dialogue().find(1)->voice_asset_id==second&&!session.assets().find(next));
 }
 fs::remove_all(folder,ec);fs::create_directories(folder);

 // Windows: through the engine, saved and reopened with every asset checked.
 {
  hybrid::HybridEngine engine;
  sim_make::ProjectSetup setup;setup.project_name="Voices";
  assert(engine.create_project(setup)&&engine.save_project_file(project));
  auto& session=engine.project();
  assert(session.dialogue().add(cue));
  assert(app::dialogue_voice::keep(session,project,1,speech,asset,why));
  assert(engine.load_voice_line_asset(asset,speech));                 // the player accepts it
  assert(engine.save_project_file(project));
 }
 {
  hybrid::HybridEngine reopened;
  assert(reopened.load_project_file(project));
  const auto& session=reopened.project();
  const auto linked=session.dialogue().find(1)->voice_asset_id;
  assert(linked==asset&&session.assets().find(linked));
 }
 fs::remove_all(folder,ec);
 return 0;
}
#else
int main(){return 0;}   // the project session headers need Windows
#endif
