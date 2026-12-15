// Compiled Blueprints as real libraries: approval, exact-file matching, the
// plain C boundary, and falling back to the interpreter. CMake builds the
// library from C++ the generator wrote (see native_blueprint_generate.cpp).
//   native_blueprint_library_test <library> <folder with the sample graph>
#include "native_blueprint_graphs.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace rt=mtb::app::blueprint_runtime;
namespace trust=mtb::app::native_trust;
namespace native=mtb::blueprint_native;
namespace fs=std::filesystem;

static int failures=0;
#define CHECK(c) do{if(!(c)){std::printf("FAILED line %d: %s\n",__LINE__,#c);++failures;}}while(0)
static std::string bytes_of(const fs::path& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};}
static void write(const fs::path& p,const std::string& s){std::ofstream(p,std::ios::binary)<<s;}

int main(int argc,char** argv){
 if(argc!=3)return 2;
 std::setvbuf(stdout,nullptr,_IONBF,0);   // a hang still shows how far it got
 const fs::path library=argv[1],sample=argv[2];
 // Published SHA-256 vectors, across the padding boundaries.
 CHECK(trust::sha256("")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
 CHECK(trust::sha256("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
 CHECK(trust::sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")=="248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
 CHECK(trust::sha256(std::string(1000000,'a'))=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

 const auto root=fs::temp_directory_path()/mtb::utf8_path("mtb native blueprints \xC3\xBC");
 std::error_code error;fs::remove_all(root,error);
 const auto project=root/"project",folder=project/rt::folder_name,compiled=folder/rt::native_folder_name;
 fs::create_directories(compiled);
 fs::copy_file(sample/"sample.mtbbp",folder/"sample.mtbbp");fs::copy_file(sample/"sample.mtbbp.values",folder/"sample.mtbbp.values");
 const auto graph=rt::read_graph_file(folder/"sample.mtbbp");
 CHECK(graph&&graph->values_ok);if(!graph)return 1;
 const auto key=rt::graph_key(graph->graph,graph->values);
 const auto target=rt::library_path(project,"sample",key);
 CHECK(rt::compiled_digests(project).empty());
 fs::copy_file(library,target);
 const auto digests=rt::compiled_digests(project);
 CHECK(digests.size()==1&&digests[0]==trust::sha256(bytes_of(library)));

 std::int64_t frame=0;int asked=0;bool answer=false;
 auto services=[&](bool offer){
  rt::Services s;
  s.game=[&](native::GameState& g){g={frame*5,100,90,frame/2,0,false,true};return true;};
  s.movie=[](native::MovieInfo& m){m={1,2,3000};return true;};
  if(offer)s.allow_native=[&](const std::string& d){++asked;return answer&&d==digests[0];};
  return s;};
 struct Run{std::vector<std::string> output;std::vector<int> moves;std::size_t compiled,notes,problems;std::string error;};
 auto play=[&](bool offer){
  Run r{};rt::ProjectBlueprints b;frame=0;
  b.start(project,services(offer));
  r.compiled=b.compiled_count();r.notes=b.notes().size();
  for(frame=1;frame<=30;++frame){b.tick();const auto c=b.take_commands();r.moves.push_back(c.jump*10+c.moves*(c.move+2));}
  r.output.assign(b.output().begin(),b.output().end());r.problems=b.problems().size();
  if(r.problems)r.error=rt::status_line(b);
  return r;};

 std::puts("interpreted, refused, approved");
 // Never asked unless the program offers it; not used when refused.
 const auto interpreted=play(false);
 CHECK(interpreted.compiled==0&&interpreted.notes==0&&asked==0&&interpreted.output.size()>20&&interpreted.problems==0);
 const auto refused=play(true);
 CHECK(refused.compiled==0&&asked==1&&refused.notes==1&&refused.output==interpreted.output);
 // Approved: the same output and commands, now from the library.
 answer=true;
 const auto used=play(true);
 CHECK(used.compiled==1&&used.notes==0&&used.problems==0);
 CHECK(used.output==interpreted.output&&used.moves==interpreted.moves);
 {rt::ProjectBlueprints b;b.start(project,services(true));b.tick();CHECK(b.restart()==1&&b.compiled_count()==1);b.stop();CHECK(!b.running());}
 CHECK(fs::exists(target));

 std::puts("errors across the boundary");
 // An error inside the library is reported like the interpreter's.
 {
  std::int64_t budget=0;
  auto failing=[&](bool offer){rt::ProjectBlueprints b;auto s=services(offer);s.game=[&](native::GameState&){return ++budget<5;};budget=0;b.start(project,s);for(int i=0;i<10;++i)b.tick();return b.problems().size()==1?rt::status_line(b):std::string("no single problem");};
  const auto a=failing(false),c=failing(true);
  CHECK(a==c&&a.find("no running stage")!=std::string::npos);
  // Even a callback that throws cannot unwind through the library.
  rt::ProjectBlueprints b;auto s=services(true);s.game=[](native::GameState&)->bool{throw 1;};b.start(project,s);b.tick();
  CHECK(b.problems().size()==1);
 }

 std::puts("changed, damaged and outdated files");
 // A changed file has another SHA-256, so the approval does not cover it.
 fs::remove(target);write(target,bytes_of(library)+"x");
 CHECK(play(true).compiled==0&&play(true).output==interpreted.output);
 // Approved but not a library, or a library for another graph.
 fs::remove(target);write(target,"not a library");
 {rt::ProjectBlueprints b;auto s=services(false);s.allow_native=[](const std::string&){return true;};b.start(project,s);CHECK(b.compiled_count()==0&&b.notes().size()==1&&b.running());}
 fs::remove(target);fs::copy_file(library,target);
 auto values=graph->values;values.begin()->second+=1;
 {fs::path v=folder/"sample.mtbbp.values";std::ofstream out(v,std::ios::binary);CHECK(rt::save_values(out,values));}
 CHECK(rt::compiled_digests(project).empty()&&play(true).compiled==0);          // edited: simply not found
 fs::copy_file(library,rt::library_path(project,"sample",rt::graph_key(graph->graph,values)));
 {rt::ProjectBlueprints b;b.start(project,services(true));CHECK(b.compiled_count()==0&&b.notes().size()==1&&b.notes()[0].text.find("another graph")!=std::string::npos);}

 std::puts("approvals");
 // Approvals: one file in one project, remembered, never inside the project.
 {
  const auto file=root/"settings"/"approved.txt";const std::string a(64,'a'),b(64,'b');
  {trust::Store s(file);CHECK(!s.approved(project,a)&&s.approve(project,{a})&&s.approved(project,a));}
  {trust::Store s(file);CHECK(s.approved(project,a)&&!s.approved(project,b)&&!s.approved(root/"copy",a));
   CHECK(s.approved(project/"."/rt::folder_name/"..",a));                        // the same folder, written differently
   CHECK(s.approve(project,{a}));}
  const auto text=bytes_of(file);CHECK(text.find('\n')==text.size()-1);              // not added twice
  write(file,"nonsense\n"+std::string(64,'z')+" x\n"+std::string(64,'A')+" x\n\n"+text);
  CHECK(trust::Store(file).approved(project,a));
  trust::Store here;CHECK(!here.approve(project,{a})&&here.approved(project,a));   // no settings folder: this run only
 }
 fs::remove_all(root,error);
 if(failures){std::printf("%d check(s) failed\n",failures);return 1;}
 std::printf("native_blueprint_library_test: all checks passed\n");return 0;
}
