#pragma once
// Runs a project's saved Blueprints during play, in the native app and in the
// editor's play test. Loads <project>/Blueprints/*.mtbbp with Core's
// serializer, runs On Start once and On Tick every frame through Core's
// GraphExecutor. One broken graph is reported and skipped; it never stops the
// others or the game. Free of Qt and <windows.h>.
//
// Node values (an Integer node's number) are in <graph>.mtbbp.values, written
// by Blueprint Studio beside each graph, because GraphNode has no properties:
//   MTBBPVAL 1 <count>
//   <node id> <value>      (count lines)
#include "blueprint_node_library.hpp"
#include "../Core/blueprint_graph_serialization.hpp"
#include "../Core/utf8_path.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <istream>
#include <locale>
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace mtb::app::blueprint_runtime {
namespace bp = mtb::blueprint;

using NodeValues=std::map<bp::NodeId,std::int64_t>;
inline constexpr const char* folder_name="Blueprints";
inline constexpr const char* graph_extension=".mtbbp";
inline constexpr const char* values_suffix=".values";
inline constexpr std::size_t max_graphs=64;
inline constexpr std::size_t max_values=100000;
inline constexpr std::size_t max_output_lines=200;

inline bool save_values(std::ostream& out,const NodeValues& values){
 out.imbue(std::locale::classic());
 out<<"MTBBPVAL 1 "<<values.size()<<'\n';
 for(const auto& [id,value]:values)out<<id<<' '<<value<<'\n';
 return bool(out);
}
// All or nothing: `values` changes only when the whole file is valid.
inline bool load_values(std::istream& in,NodeValues& values){
 in.imbue(std::locale::classic());
 std::string magic;int version=0;std::size_t count=0;
 in.width(16);
 if(!(in>>magic>>version>>count)||magic!="MTBBPVAL"||version!=1||count>max_values)return false;
 NodeValues read;
 for(std::size_t i=0;i<count;++i){
  bp::NodeId id=0;std::int64_t value=0;
  if(!(in>>id>>value)||id==0||!read.emplace(id,value).second)return false;
 }
 in>>std::ws;
 if(!in.eof())return false;
 values=std::move(read);
 return true;
}

// What the graphs asked the player to do this frame.
struct Commands { bool jump=false,moves=false; int move=0; };
// The game and timeline the graphs run beside. Leave a function empty when
// there is none; nodes that need it then report that.
struct Services {
 std::function<bool(blueprint_native::GameState&)> game;
 std::function<bool(blueprint_native::MovieInfo&)> movie;
};

struct Problem { std::string graph; bp::NodeId node=0; std::string text; };

class ProjectBlueprints {
public:
 // Loads every graph of the project (a folder without Blueprints is fine and
 // runs nothing) and triggers On Start. Returns how many graphs are running.
 std::size_t start(const std::filesystem::path& project_folder,Services services={}){
  folder_=project_folder;services_=std::move(services);
  return restart();
 }
 // Reloads from disk and starts again with fresh counters.
 std::size_t restart(){
  clear();
  if(folder_.empty())return 0;
  std::error_code error;
  const auto folder=folder_/folder_name;
  if(!std::filesystem::is_directory(folder,error))return 0;
  std::vector<std::filesystem::path> files;
  for(std::filesystem::directory_iterator it(folder,error),end;!error&&it!=end;it.increment(error)){
   std::error_code type_error;
   if(it->path().extension()==graph_extension&&it->is_regular_file(type_error))files.push_back(it->path());
  }
  if(error)report("Blueprints",0,"the folder could not be read completely");
  std::sort(files.begin(),files.end());
  if(files.size()>max_graphs){
   report("Blueprints",0,"only the first "+std::to_string(max_graphs)+" graphs run");
   files.resize(max_graphs);
  }
  engine_=std::make_unique<Engine>(*this);
  for(const auto& file:files)load(file);
  step(true);
  return graphs_.size();
 }
 // One frame: fires every On Tick node and runs what is pending.
 void tick(){step(false);}
 void stop(){clear();folder_.clear();services_={};}
 // What Player Jump and Player Move asked for since the last call.
 Commands take_commands(){return std::exchange(commands_,{});}

 [[nodiscard]] bool running()const{return !graphs_.empty();}
 [[nodiscard]] std::size_t graph_count()const{return graphs_.size();}
 // Newest last; at most max_output_lines.
 [[nodiscard]] const std::deque<std::string>& output()const{return output_;}
 [[nodiscard]] const std::vector<Problem>& problems()const{return problems_;}
 // Print lines since start, including ones no longer kept.
 [[nodiscard]] std::uint64_t printed()const{return printed_;}

private:
 struct Graph { std::string name; bp::GraphId id=0; std::vector<bp::NodeId> starts,ticks; NodeValues values; std::map<bp::NodeId,std::int64_t> counters; bool faulted=false; };
 struct Engine {
  bp::NodeRegistry registry;
  bp::BlueprintExecutionHooks hooks{256U};
  bp::GraphExecutor executor;
  explicit Engine(ProjectBlueprints& owner):executor(registry,hooks,limits()){
   blueprint_nodes::register_nodes(registry,{
    [&owner](bp::GraphId g,bp::NodeId,const bp::Value& v){owner.print(g,v);},
    [&owner](bp::GraphId g,bp::NodeId n){const auto& values=owner.at(g).values;const auto it=values.find(n);return it==values.end()?std::int64_t{0}:it->second;},
    [&owner](bp::GraphId g,bp::NodeId n){return ++owner.at(g).counters[n];},
    [&owner](blueprint_native::GameState& s){return owner.services_.game&&owner.services_.game(s);},
    [&owner](blueprint_native::MovieInfo& m){return owner.services_.movie&&owner.services_.movie(m);},
    [&owner]{if(!owner.services_.game)return false;owner.commands_.jump=true;return true;},
    [&owner](std::int64_t d){if(!owner.services_.game)return false;owner.commands_.moves=true;owner.commands_.move=d>0?1:d<0?-1:0;return true;}});
   hooks.profiler().set_enabled(false);   // play, not debugging
  }
  // Tighter than the editor's: this runs inside the game's frame.
  static bp::ExecutionLimits limits(){bp::ExecutionLimits l;l.max_nodes_per_tick=20000U;l.max_pending=20000U;return l;}
 };

 void clear(){engine_.reset();graphs_.clear();output_.clear();problems_.clear();printed_=0;commands_={};}
 Graph& at(bp::GraphId id){return graphs_.at(static_cast<std::size_t>(id-1));}
 void report(std::string graph,bp::NodeId node,std::string text){problems_.push_back({std::move(graph),node,std::move(text)});}
 void print(bp::GraphId g,const bp::Value& v){
  ++printed_;
  output_.push_back(at(g).name+": "+blueprint_nodes::value_text(v));
  if(output_.size()>max_output_lines)output_.pop_front();
 }

 void load(const std::filesystem::path& file){
  Graph g;g.name=path_utf8(file.stem());
  bp::GraphDocument doc;
  {
   std::ifstream in(file,std::ios::binary);
   if(!in||!bp::load_graph_document(in,doc)){report(g.name,0,"the file could not be read");return;}
  }
  bool needs_values=false;
  for(const auto& n:doc.nodes){
   if(!blueprint_nodes::info(n.type_id)){report(g.name,n.id,"unknown node type "+std::to_string(n.type_id));return;}
   if(!blueprint_nodes::matches_library(n)){report(g.name,n.id,"the node's pins do not match its type");return;}
   if(n.type_id==blueprint_nodes::OnStart)g.starts.push_back(n.id);
   if(n.type_id==blueprint_nodes::OnTick)g.ticks.push_back(n.id);
   if(n.type_id==blueprint_nodes::Integer)needs_values=true;
  }
  if(g.starts.empty()&&g.ticks.empty())return;   // nothing can start it
  if(needs_values){
   auto path=file;path+=values_suffix;
   std::ifstream in(path,std::ios::binary);
   // Never run with made-up zeros: say what to do instead.
   if(!in||!load_values(in,g.values)){report(g.name,0,"its node values are missing; open and save it in Blueprint Studio");return;}
  }
  // Copied graph files can share an id, so each gets its own here.
  g.id=doc.id=graphs_.size()+1;
  const auto result=engine_->executor.load(doc);
  if(!result.ok()){report(g.name,result.node,result.problem==bp::LoadProblem::RequiredInputUnconnected?"a required input is not connected":"the graph is not valid");return;}
  graphs_.push_back(std::move(g));
 }

 void step(bool starting){
  for(auto& g:graphs_){
   if(g.faulted)continue;
   for(const auto node:starting?g.starts:g.ticks)engine_->executor.trigger(g.id,node);
   if(engine_->executor.tick(g.id)==bp::TickResult::Faulted){
    g.faulted=true;
    const auto e=engine_->executor.error(g.id);
    report(g.name,e.node,e.message);
   }
  }
 }

 std::filesystem::path folder_;
 Services services_;
 Commands commands_;
 std::vector<Graph> graphs_;
 std::unique_ptr<Engine> engine_;
 std::deque<std::string> output_;
 std::vector<Problem> problems_;
 std::uint64_t printed_=0;
};

// The HUD line: the newest problem, else the newest output, else nothing.
inline std::string status_line(const ProjectBlueprints& b){
 if(!b.problems().empty()){
  const auto& p=b.problems().back();
  return "Blueprint "+p.graph+(p.node?" node "+std::to_string(p.node):std::string())+": "+p.text;
 }
 return b.output().empty()?std::string():b.output().back();
}

} // namespace mtb::app::blueprint_runtime
