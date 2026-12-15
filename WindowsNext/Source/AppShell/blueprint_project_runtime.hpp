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
#include "native_blueprint_library.hpp"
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
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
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

// ---- Compiled graphs: <project>/Blueprints/Native/<class>.<key><.dll>
inline constexpr const char* native_folder_name="Native";
// Raise when the generator's output for the same graph changes meaning.
inline constexpr int generator_revision=1;

// A C++ identifier from any graph name; different names give different ones.
inline std::string class_name(std::string_view name){
 static constexpr char hex[]="0123456789abcdef";
 std::string out=name.empty()?"Graph_":"Graph";   // no "__", which C++ reserves
 for(const char ch:name){
  const auto c=static_cast<unsigned char>(ch);
  if((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z'))out+=ch;
  else{out+='_';out+=hex[c>>4U];out+=hex[c&15U];}
 }
 return out;
}
// Identifies exactly one graph with its values, so a library built before the
// last edit is simply not found and the graph is interpreted.
inline std::string graph_key(const bp::GraphDocument& graph,const NodeValues& values){
 std::ostringstream text;text.imbue(std::locale::classic());
 text<<generator_revision<<' '<<blueprint_native::library_version<<'\n';
 if(!bp::save_graph_document(text,graph))return {};
 save_values(text,values);
 return native_trust::sha256(text.str()).substr(0,32);
}
inline std::filesystem::path library_path(const std::filesystem::path& project,std::string_view graph,const std::string& key){
 return project/folder_name/native_folder_name/utf8_path(class_name(graph)+"."+key+native_blueprint::library_suffix);
}

struct GraphFile { std::string name; bp::GraphDocument graph; NodeValues values; bool values_ok=false; };
// Reads a graph and its values; nothing when the graph itself is unreadable.
inline std::optional<GraphFile> read_graph_file(const std::filesystem::path& file){
 GraphFile out;out.name=path_utf8(file.stem());
 std::ifstream in(file,std::ios::binary);
 if(!in||!bp::load_graph_document(in,out.graph))return std::nullopt;
 auto path=file;path+=values_suffix;
 std::ifstream values(path,std::ios::binary);
 out.values_ok=values&&load_values(values,out.values);
 return out;
}
inline std::vector<std::filesystem::path> graph_files(const std::filesystem::path& project,bool* complete=nullptr){
 std::vector<std::filesystem::path> files;std::error_code error;
 for(std::filesystem::directory_iterator it(project/folder_name,error),end;!error&&it!=end;it.increment(error)){
  std::error_code type_error;
  if(it->path().extension()==graph_extension&&it->is_regular_file(type_error))files.push_back(it->path());
 }
 if(complete)*complete=!error;
 std::sort(files.begin(),files.end());
 return files;
}
// SHA-256 of every compiled graph that Play would use. Only reads the files.
inline std::vector<std::string> compiled_digests(const std::filesystem::path& project){
 std::vector<std::string> out;
 auto files=graph_files(project);if(files.size()>max_graphs)files.resize(max_graphs);
 for(const auto& file:files){
  const auto g=read_graph_file(file);if(!g)continue;
  const auto path=library_path(project,g->name,graph_key(g->graph,g->values));
  std::error_code error;const auto size=std::filesystem::file_size(path,error);
  if(error||!size||size>native_blueprint::max_library_bytes)continue;
  std::ifstream in(path,std::ios::binary);std::string bytes(static_cast<std::size_t>(size),'\0');
  if(in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))out.push_back(native_trust::sha256(bytes));
 }
 return out;
}

// What the graphs asked the player to do this frame.
struct Commands { bool jump=false,moves=false; int move=0; };
// The game and timeline the graphs run beside. Leave a function empty when
// there is none; nodes that need it then report that.
struct Services {
 std::function<bool(blueprint_native::GameState&)> game;
 std::function<bool(blueprint_native::MovieInfo&)> movie;
 // Says whether a compiled graph with this SHA-256 may be loaded. Empty means
 // never: compiled files are then not even opened.
 std::function<bool(const std::string&)> allow_native;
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
  bool complete=true;
  auto files=graph_files(folder_,&complete);
  if(!complete)report("Blueprints",0,"the folder could not be read completely");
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
 // How many of them run as compiled code.
 [[nodiscard]] std::size_t compiled_count()const{return static_cast<std::size_t>(std::count_if(graphs_.begin(),graphs_.end(),[](const Graph& g){return bool(g.compiled);}));}
 // Why an existing compiled file was not used; the graph is interpreted then.
 [[nodiscard]] const std::vector<Problem>& notes()const{return notes_;}
 // Newest last; at most max_output_lines.
 [[nodiscard]] const std::deque<std::string>& output()const{return output_;}
 [[nodiscard]] const std::vector<Problem>& problems()const{return problems_;}
 // Print lines since start, including ones no longer kept.
 [[nodiscard]] std::uint64_t printed()const{return printed_;}

private:
 // The program as a compiled graph sees it.
 struct NativeHost final : blueprint_native::Host {
  ProjectBlueprints& owner;std::string name;
  NativeHost(ProjectBlueprints& o,std::string n):owner(o),name(std::move(n)){}
  void print(std::string_view t)override{owner.print(name,std::string(t));}
  bool game(blueprint_native::GameState& s)override{return owner.services_.game&&owner.services_.game(s);}
  bool movie(blueprint_native::MovieInfo& m)override{return owner.services_.movie&&owner.services_.movie(m);}
  bool jump()override{return owner.ask_jump();}
  bool move(std::int64_t d)override{return owner.ask_move(d);}
 };
 struct Graph { std::unique_ptr<NativeHost> host; std::unique_ptr<native_blueprint::Library> compiled; std::string name; bp::GraphId id=0; std::vector<bp::NodeId> starts,ticks; NodeValues values; std::map<bp::NodeId,std::int64_t> counters; bool faulted=false; };
 struct Engine {
  bp::NodeRegistry registry;
  bp::BlueprintExecutionHooks hooks{256U};
  bp::GraphExecutor executor;
  explicit Engine(ProjectBlueprints& owner):executor(registry,hooks,limits()){
   blueprint_nodes::register_nodes(registry,{
    [&owner](bp::GraphId g,bp::NodeId,const bp::Value& v){owner.print(owner.at(g).name,blueprint_nodes::value_text(v));},
    [&owner](bp::GraphId g,bp::NodeId n){const auto& values=owner.at(g).values;const auto it=values.find(n);return it==values.end()?std::int64_t{0}:it->second;},
    [&owner](bp::GraphId g,bp::NodeId n){return ++owner.at(g).counters[n];},
    [&owner](blueprint_native::GameState& s){return owner.services_.game&&owner.services_.game(s);},
    [&owner](blueprint_native::MovieInfo& m){return owner.services_.movie&&owner.services_.movie(m);},
    [&owner]{return owner.ask_jump();},
    [&owner](std::int64_t d){return owner.ask_move(d);}});
   hooks.profiler().set_enabled(false);   // play, not debugging
  }
  // Tighter than the editor's: this runs inside the game's frame.
  static bp::ExecutionLimits limits(){bp::ExecutionLimits l;l.max_nodes_per_tick=20000U;l.max_pending=20000U;return l;}
 };

 void clear(){engine_.reset();graphs_.clear();output_.clear();problems_.clear();notes_.clear();printed_=0;commands_={};}
 bool ask_jump(){if(!services_.game)return false;commands_.jump=true;return true;}
 bool ask_move(std::int64_t d){if(!services_.game)return false;commands_.moves=true;commands_.move=d>0?1:d<0?-1:0;return true;}
 Graph& at(bp::GraphId id){return graphs_.at(static_cast<std::size_t>(id-1));}
 void report(std::string graph,bp::NodeId node,std::string text){problems_.push_back({std::move(graph),node,std::move(text)});}
 void print(const std::string& graph,const std::string& text){
  ++printed_;
  output_.push_back(graph+": "+text);
  if(output_.size()>max_output_lines)output_.pop_front();
 }

 void load(const std::filesystem::path& file){
  Graph g;g.name=path_utf8(file.stem());
  auto read=read_graph_file(file);
  if(!read){report(g.name,0,"the file could not be read");return;}
  auto& doc=read->graph;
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
   // Never run with made-up zeros: say what to do instead.
   if(!read->values_ok){report(g.name,0,"its node values are missing; open and save it in Blueprint Studio");return;}
  }
  const auto key=services_.allow_native?graph_key(doc,read->values):std::string();
  g.values=std::move(read->values);
  // Copied graph files can share an id, so each gets its own here.
  g.id=doc.id=graphs_.size()+1;
  const auto result=engine_->executor.load(doc);
  if(!result.ok()){report(g.name,result.node,result.problem==bp::LoadProblem::RequiredInputUnconnected?"a required input is not connected":"the graph is not valid");return;}
  // The interpreter accepted it, so it can always stand in for the library.
  if(!key.empty()){
   const auto path=library_path(folder_,g.name,key);std::error_code missing;
   if(std::filesystem::exists(path,missing)){
    std::string why;const auto l=Engine::limits();
    g.host=std::make_unique<NativeHost>(*this,g.name);
    g.compiled=native_blueprint::Library::load(path,key,services_.allow_native,*g.host,{l.max_nodes_per_tick,l.max_pending},why);
    if(!g.compiled)notes_.push_back({g.name,0,why});
   }
  }
  graphs_.push_back(std::move(g));
 }

 void step(bool starting){
  for(auto& g:graphs_){
   if(g.faulted)continue;
   if(g.compiled){
    if(!(starting?g.compiled->start():g.compiled->tick())){g.faulted=true;auto e=g.compiled->error();report(g.name,e.node,std::move(e.text));}
    continue;
   }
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
 std::vector<Problem> problems_,notes_;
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
