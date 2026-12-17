// Game and Movie nodes against the real stage::StagePlay and project session.
#include "../Source/AppShell/blueprint_play.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace mtb::blueprint;
namespace nodes=mtb::app::blueprint_nodes;
namespace rt=mtb::app::blueprint_runtime;
namespace play=mtb::app::blueprint_play;
namespace fs=std::filesystem;
using mtb::stage::PlayInput;

static int failures=0;
#define CHECK(c) do{if(!(c)){std::printf("FAILED line %d: %s\n",__LINE__,#c);++failures;}}while(0)
static NodeId add(GraphDocument& g,std::uint32_t type){
 GraphNode n;n.id=g.nodes.size()+1;n.type_id=type;
 for(const auto& p:nodes::info(type)->pins)n.pins.push_back({p.id,p.dir,p.type,p.required});
 g.nodes.push_back(n);return n.id;
}
static void save(const fs::path& folder,const char* name,const GraphDocument& g,const rt::NodeValues& values){
 std::ofstream a(folder/(std::string(name)+".mtbbp"),std::ios::binary),b(folder/(std::string(name)+".mtbbp.values"),std::ios::binary);
 CHECK(bool(save_graph_document(a,g))&&rt::save_values(b,values));
}
// A timeline shaped like HybridProjectSession's.
struct Session {
 struct Clip{std::uint64_t end;std::uint64_t end_ms()const{return end;}};
 struct Cue{std::uint64_t end_ms;};
 struct Timeline{std::vector<Clip> list;const std::vector<Clip>& clips()const{return list;}} timeline;
 struct Dialogue{std::vector<Cue> list;const std::vector<Cue>& cues()const{return list;}std::size_t size()const{return list.size();}} lines;
 const Timeline& media_timeline()const{return timeline;}const Dialogue& dialogue()const{return lines;}
};

int main(){
 const auto project=fs::temp_directory_path()/"mtb blueprint play";
 const auto folder=project/rt::folder_name;
 std::error_code error;fs::remove_all(project,error);fs::create_directories(folder);

 // On Tick -> Player Move(1) -> Player Jump; On Start -> Print(timeline length).
 {GraphDocument g;g.id=1;
  const auto t=add(g,nodes::OnTick),one=add(g,nodes::Integer),move=add(g,nodes::PlayerMove),jump=add(g,nodes::PlayerJump);
  const auto s=add(g,nodes::OnStart),line=add(g,nodes::TimelineInfo),print=add(g,nodes::Print);
  g.connections={{{t,1},{move,1}},{{one,1},{move,3}},{{move,2},{jump,1}},{{s,1},{print,1}},{{line,3},{print,3}}};
  save(folder,"a",g,{{one,1}});}
 // On Tick -> Print(x)
 {GraphDocument g;g.id=1;const auto t=add(g,nodes::OnTick),pos=add(g,nodes::PlayerPosition),print=add(g,nodes::Print);
  g.connections={{{t,1},{print,1}},{{pos,1},{print,3}}};save(folder,"b",g,{});}

 Session session;session.timeline.list={{4000},{9000}};session.lines.list={{9500}};
 const auto movie=play::read_movie(session);
 CHECK(movie.clips==2&&movie.lines==1&&movie.length_ms==9500);

 mtb::stage::StagePlay game;CHECK(game.reset());
 rt::ProjectBlueprints b;play::Driver driver;
 CHECK(b.start(project,{[&](auto& s){s=play::read(game);return true;},[&](auto& m){m=movie;return true;}})==2);
 CHECK(b.problems().empty()&&b.output().front()=="a: 9500");
 const double x0=game.player().x;
 int jumps=0;bool was_grounded=false;
 for(int i=0;i<150;++i){
  b.tick();
  const bool grounded=game.player().grounded;
  if(was_grounded&&!grounded)++jumps;
  was_grounded=grounded;
  CHECK(game.update(1.0/60,driver.apply({},b.take_commands())));
 }
 CHECK(game.player().x>x0+60);                              // walked right without a key held
 CHECK(jumps>=2);                                           // asks every frame, still jumps again after landing
 CHECK(b.problems().empty());
 CHECK(b.output().back().rfind("b: ",0)==0&&b.output().back()!="b: "+std::to_string(std::llround(x0)));

 // The player's own key wins; commands are taken once.
 driver.reset();
 PlayInput held;held.move=-1;
 CHECK(driver.apply(held,{false,true,1}).move==-1&&driver.apply({},{false,true,1}).move==1);
 CHECK(driver.apply({},{true,false,0}).jump&&!driver.apply({},{true,false,0}).jump&&driver.apply({},{true,false,0}).jump);
 b.tick();CHECK(b.take_commands().jump&&!b.take_commands().jump);

 // Without a game or timeline the nodes say so; they never invent values.
 rt::ProjectBlueprints alone;alone.start(project);alone.tick();
 CHECK(alone.problems().size()==2&&alone.output().empty());
 CHECK(alone.problems()[0].text.find("timeline")!=std::string::npos&&alone.problems()[1].text.find("running stage")!=std::string::npos);

 fs::remove_all(project,error);
 if(failures){std::printf("%d check(s) failed\n",failures);return 1;}
 std::printf("stage_blueprint_play_test: all checks passed\n");return 0;
}
