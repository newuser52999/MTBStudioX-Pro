// The project's Blueprints as the native app and the editor's play test run
// them: files on disk in, Print output and problems out.
#include "../Source/AppShell/blueprint_project_runtime.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>

using namespace mtb::blueprint;
namespace nodes=mtb::app::blueprint_nodes;
namespace rt=mtb::app::blueprint_runtime;
namespace fs=std::filesystem;

static int failures=0;
#define CHECK(c) do{if(!(c)){std::printf("FAILED line %d: %s\n",__LINE__,#c);++failures;}}while(0)

static GraphNode node(NodeId id,std::uint32_t type){
 GraphNode n;n.id=id;n.type_id=type;
 for(const auto& p:nodes::info(type)->pins)n.pins.push_back({p.id,p.dir,p.type,p.required});
 return n;
}
static void write(const fs::path& file,const GraphDocument& g){
 std::ofstream out(file,std::ios::binary);CHECK(bool(save_graph_document(out,g)));
}
static void write_values(fs::path file,const rt::NodeValues& v){
 file+=rt::values_suffix;std::ofstream out(file,std::ios::binary);CHECK(rt::save_values(out,v));
}
// On Start -> Print(Integer op Integer)
static GraphDocument sum(std::uint32_t op=nodes::Add){
 GraphDocument g;g.id=7;
 g.nodes={node(1,nodes::OnStart),node(2,nodes::Integer),node(3,nodes::Integer),node(4,op),node(5,nodes::Print)};
 g.connections={{{1,1},{5,1}},{{2,1},{4,1}},{{3,1},{4,2}},{{4,3},{5,3}}};
 return g;
}
// On Tick -> Counter -> Print(count)
static GraphDocument ticking(){
 GraphDocument g;g.id=7;   // same id as sum(): files can share ids
 g.nodes={node(1,nodes::OnTick),node(2,nodes::Counter),node(3,nodes::Print)};
 g.connections={{{1,1},{2,1}},{{2,2},{3,1}},{{2,3},{3,3}}};
 return g;
}

int main(){
 const auto project=fs::temp_directory_path()/mtb::utf8_path("mtb blueprint runtime \xC3\xBCn\xC3\xAF");
 const auto folder=project/rt::folder_name;
 std::error_code error;
 fs::remove_all(project,error);

 rt::ProjectBlueprints b;
 CHECK(b.start(project)==0&&b.problems().empty());       // no folder: nothing runs, no complaint
 fs::create_directories(folder);

 // On Start runs once, values come from the side file, ids may repeat.
 write(folder/"a.mtbbp",sum());write_values(folder/"a.mtbbp",{{2,40},{3,-2}});
 write(folder/"b.mtbbp",ticking());
 CHECK(b.start(project)==2);
 CHECK(b.problems().empty());
 CHECK(b.output().size()==1&&b.output().back()=="a: 38");
 b.tick();b.tick();b.tick();
 CHECK(b.printed()==4&&b.output().back()=="b: 3");
 CHECK(rt::status_line(b)=="b: 3");
 // Output is bounded however long the game runs.
 for(int i=0;i<500;++i)b.tick();
 CHECK(b.output().size()==rt::max_output_lines&&b.printed()==504);
 // Restart: fresh counters.
 CHECK(b.restart()==2);b.tick();
 CHECK(b.output().back()=="b: 1");

 // One broken graph is reported; the others still run.
 {std::ofstream out(folder/"c.mtbbp");out<<"garbage";}
 write(folder/"d.mtbbp",sum());                          // Integer nodes, no values file
 {auto g=sum();g.connections.erase(g.connections.begin()+2);write(folder/"e.mtbbp",g);write_values(folder/"e.mtbbp",{});}
 {GraphDocument g;g.id=1;GraphNode n;n.id=1;n.type_id=999;g.nodes={n};write(folder/"f.mtbbp",g);}
 {auto g=ticking();g.nodes[1].pins.pop_back();g.connections.pop_back();write(folder/"g.mtbbp",g);}   // pins differ from the library
 CHECK(b.restart()==2);
 CHECK(b.problems().size()==5);
 CHECK(b.output().size()==1&&b.output().back()=="a: 38");
 bool told=false;for(const auto& p:b.problems())told=told||(p.graph=="d"&&p.text.find("Blueprint Studio")!=std::string::npos);
 CHECK(told);
 for(const auto* f:{"c.mtbbp","d.mtbbp","e.mtbbp","e.mtbbp.values","f.mtbbp","g.mtbbp"})fs::remove(folder/f);

 // Overflow and an endless loop fault their own graph once, not the game.
 write(folder/"c.mtbbp",sum(nodes::Multiply));write_values(folder/"c.mtbbp",{{2,std::numeric_limits<std::int64_t>::max()},{3,2}});
 {
  GraphDocument g;g.id=3;g.nodes={node(1,nodes::OnTick),node(2,nodes::Sequence)};
  g.connections={{{1,1},{2,1}},{{2,2},{2,1}}};write(folder/"d.mtbbp",g);
 }
 CHECK(b.restart()==4);
 CHECK(b.problems().size()==1&&b.problems()[0].graph=="c"&&b.problems()[0].text.find("too large")!=std::string::npos);
 for(int i=0;i<5;++i)b.tick();
 CHECK(b.problems().size()==2&&b.problems()[1].graph=="d");
 CHECK(b.output().back()=="b: 5");

 // Checked arithmetic at the limits.
 {
  using L=std::numeric_limits<std::int64_t>;std::int64_t r=0;
  CHECK(nodes::add_checked(L::max(),0,r)&&r==L::max());
  CHECK(!nodes::add_checked(L::max(),1,r)&&!nodes::add_checked(L::min(),-1,r));
  CHECK(nodes::multiply_checked(L::min(),1,r)&&r==L::min());
  CHECK(nodes::multiply_checked(-3,-4,r)&&r==12&&nodes::multiply_checked(-3,4,r)&&r==-12&&nodes::multiply_checked(3,-4,r)&&r==-12);
  CHECK(!nodes::multiply_checked(L::min(),-1,r)&&!nodes::multiply_checked(-1,L::min(),r));
  CHECK(!nodes::multiply_checked(L::max(),-2,r)&&!nodes::multiply_checked(-2,L::max(),r)&&!nodes::multiply_checked(L::min(),L::min(),r));
 }
 // Values files: round trip, and nothing half-read.
 {
  rt::NodeValues v{{1,-5},{9,std::numeric_limits<std::int64_t>::max()}},back;
  std::stringstream s;CHECK(rt::save_values(s,v)&&rt::load_values(s,back)&&back==v);
  for(const char* bad:{"","MTBBPVAL 2 0","MTBBPVAL 1 2\n1 5\n","MTBBPVAL 1 1\n0 5\n","MTBBPVAL 1 2\n1 5\n1 6\n","MTBBPVAL 1 0 extra","MTBBPVAL 1 999999999999"}){
   std::istringstream in(bad);CHECK(!rt::load_values(in,back)&&back==v);
  }
  std::istringstream empty("MTBBPVAL 1 0\n");CHECK(rt::load_values(empty,back)&&back.empty());
 }
 b.stop();CHECK(!b.running()&&b.output().empty());
 fs::remove_all(project,error);
 if(failures){std::printf("%d check(s) failed\n",failures);return 1;}
 std::printf("blueprint_project_runtime_test: all checks passed\n");
 return 0;
}
