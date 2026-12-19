// Dialogue lines are saved and loaded with the project (file version 9).
#include "../Source/Core/hybrid_project_persistence.hpp"
#include <cassert>
#include <sstream>
#include <string>
using namespace mtb::sim_make;
using mtb::audio::DialogueCue;

static ProjectSetup setup_named(const char* name){
 ProjectSetup s;s.project_name=name;s.engine=EngineId::Fighting;s.dimension=WorldDimension::TwoD;
 s.physics=mtb::stage::PhysicsProvider::MTBX;return s;
}
static std::string saved(const HybridProjectSession& session){
 std::stringstream out;assert(save_project(out,session));return out.str();
}
// Replace the dialogue block (between the stage state and the video scenes) in a saved file.
static std::string with_dialogue(const std::string& text,const std::string& block){
 const auto at=text.rfind("\"MTB_STAGE_STATE_1"),scenes=text.rfind("\"MTBVIDEO_SCENES 1");
 assert(at!=std::string::npos&&scenes!=std::string::npos);
 const auto end=text.find("\"\n",at+1);   // closing quote of the stage state block
 assert(end!=std::string::npos&&end<scenes);
 return text.substr(0,end+2)+block+text.substr(scenes);
}
static bool loads(const std::string& text,HybridProjectSession& into){
 std::stringstream in(text);return load_project(in,into);
}

int main(){
 HybridProjectSession original;
 assert(original.create(setup_named("Dialogue project")));
 assert(original.dialogue().size()==0);

 // 1. Round trip keeps every field, including awkward text, and keeps time order.
 const std::string tricky="She said \"run\"\\ now.\nSecond line \xE2\x80\x94 caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC";
 assert(original.dialogue().add({7,4000,6500,"Later line","en",0}));
 assert(original.dialogue().add({3,1000,2500,tricky,"fr-CA",42}));
 assert(original.dialogue().add({9,1000,1800,"Same start, higher id","ja",0}));
 const auto text=saved(original);
 assert(text.compare(0,12,"MTBHYBRID 9\n")==0);
 HybridProjectSession restored;
 assert(loads(text,restored));
 const auto& cues=restored.dialogue().cues();
 assert(cues.size()==3);
 assert(cues[0].id==3&&cues[1].id==9&&cues[2].id==7);
 assert(cues[0].start_ms==1000&&cues[0].end_ms==2500&&cues[0].text==tricky&&
        cues[0].locale=="fr-CA"&&cues[0].voice_asset_id==42);
 assert(cues[2].text=="Later line"&&cues[2].locale=="en");
 // Saving the restored project gives the same file.
 assert(saved(restored)==text);
 // The active line at a time point survives too.
 const auto active=restored.dialogue().active_subtitles(1500);
 assert(active.size()==2&&active[0]->id==3&&active[1]->id==9);

 // 2. An empty dialogue saves as a zero count and loads empty.
 HybridProjectSession empty;assert(empty.create(setup_named("No lines")));
 const auto empty_text=saved(empty);
 assert(empty_text.size()>=2&&empty_text.find("\n0\n\"MTBVIDEO_SCENES 1")!=std::string::npos);
 HybridProjectSession empty_loaded;assert(loads(empty_text,empty_loaded)&&empty_loaded.dialogue().size()==0);

 // 3. A version 7 file (no scenes or dialogue block) still opens, with no lines.
 auto v7=with_dialogue(text,"");
 v7.erase(v7.rfind("\"MTBVIDEO_SCENES 1"));
 v7.replace(0,12,"MTBHYBRID 7\n");
 HybridProjectSession v7_loaded;assert(loads(v7,v7_loaded)&&v7_loaded.dialogue().size()==0);
 // But a version 9 file missing its dialogue block is damaged.
 HybridProjectSession keep;assert(keep.create(setup_named("Keep this")));
 assert(keep.dialogue().add({1,0,100,"Keep me","en",0}));
 assert(!loads(with_dialogue(text,""),keep));

 // 4. Damaged dialogue blocks are refused and leave the open project alone.
 const char* damaged[]={
  "1\n0 0 100 0 \"Zero id\" \"en\"\n",                 // id 0
  "2\n5 0 100 0 \"A\" \"en\"\n5 200 300 0 \"B\" \"en\"\n", // repeated id
  "1\n5 100 100 0 \"No length\" \"en\"\n",             // end == start
  "1\n5 200 100 0 \"Backwards\" \"en\"\n",             // end before start
  "1\n5 0 86400001 0 \"Over a day\" \"en\"\n",         // past 24 hours
  "1\n5 0 100 0 \"\" \"en\"\n",                        // empty text
  "1\n5 0 100 0 \"No locale\" \"\"\n",                 // empty locale
  "2\n5 0 100 0 \"Only one\" \"en\"\n",                // count says two
  "1\n5 0 100 0 \"Unclosed \"en\"\n",                  // broken quoting
  "1\n5 0 100 0 \"Text\" \"en us\"\n",               // space in the locale
  "1\n5 0 100 0 \"Text\" \"<en>\"\n",                 // not a language code
  "1\n5 -3 100 0 \"Negative\" \"en\"\n",               // negative time
  "10001\n",                                           // over the limit
  "x\n",                                               // not a number
  "1\n5 0 100 0 \"Fine\" \"en\"\ntrailing\n",          // junk after the block
 };
 for(const char* block:damaged){
  assert(!loads(with_dialogue(text,block),keep));
  assert(keep.setup().project_name=="Keep this");
  assert(keep.dialogue().size()==1&&keep.dialogue().cues()[0].text=="Keep me");
 }
 // A too-long line (over 4096 bytes) is refused as well.
 assert(!loads(with_dialogue(text,"1\n5 0 100 0 \""+std::string(4097,'a')+"\" \"en\"\n"),keep));
 assert(loads(with_dialogue(text,"1\n5 0 100 0 \""+std::string(4096,'a')+"\" \"en\"\n"),keep));
 assert(keep.dialogue().size()==1&&keep.dialogue().cues()[0].text.size()==4096);

 // A line whose language code cannot be saved back is refused on save too.
 {HybridProjectSession odd;assert(odd.create(setup_named("Odd locale")));
  assert(odd.dialogue().add({1,0,100,"Hi","en us",0}));
  std::stringstream sink;assert(!save_project(sink,odd));}

 // 5. Starting a new project clears the lines; a closed session does not save.
 assert(restored.create(setup_named("Fresh")));
 assert(restored.dialogue().size()==0);
 HybridProjectSession closed;std::stringstream sink;
 assert(!save_project(sink,closed));

 // 6. A future version is still refused.
 auto v10=text;v10.replace(0,12,"MTBHYBRID 10\n");
 assert(!loads(v10,keep));
 return 0;
}
