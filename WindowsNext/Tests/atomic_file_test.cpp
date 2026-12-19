#include "../Source/AppShell/atomic_file.hpp"
#include <cassert>
#include <fstream>
#include <string>
namespace fs=std::filesystem;
namespace {
std::string read(const fs::path& path){
 std::ifstream in(path);
 return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
}
bool rename_over(const fs::path& from,const fs::path& to){
 std::error_code ec;
 fs::rename(from,to,ec);
 return !ec;
}
auto writer(const char* text){
 return [text](const fs::path& path){std::ofstream out(path);out<<text;return bool(out);};
}
}
int main(){
 const auto base=fs::temp_directory_path()/"mtb_atomic_file_test";
 fs::remove_all(base);
 const auto target=base/"settings"/"preferences.cfg";
 auto temporary=target;temporary+=".tmp";

 // A first save creates the folder and the file.
 assert(mtb::app::save_atomically(target,writer("first"),rename_over));
 assert(read(target)=="first"&&!fs::exists(temporary));

 // A writer that fails leaves the old file alone and no temporary behind.
 assert(!mtb::app::save_atomically(target,[](const fs::path& path){
  std::ofstream out(path);out<<"half";return false;
 },rename_over));
 assert(read(target)=="first"&&!fs::exists(temporary));

 // So does a replace that fails, and a writer that throws.
 assert(!mtb::app::save_atomically(target,writer("second"),[](const fs::path&,const fs::path&){return false;}));
 assert(read(target)=="first"&&!fs::exists(temporary));
 assert(!mtb::app::save_atomically(target,[](const fs::path&)->bool{throw std::runtime_error("disk");},rename_over));
 assert(read(target)=="first"&&!fs::exists(temporary));
 assert(!mtb::app::save_atomically(target,writer("second"),[](const fs::path&,const fs::path&)->bool{throw std::runtime_error("move");}));
 assert(read(target)=="first"&&!fs::exists(temporary));

 // A temporary left by an earlier crash does not stop the next save.
 {std::ofstream out(temporary);out<<"stale";}
 assert(mtb::app::save_atomically(target,writer("third"),rename_over));
 assert(read(target)=="third"&&read(temporary)=="stale");

 // With a backup, the replaced file is kept.
 auto backup=target;backup+=".bak";
 assert(mtb::app::save_atomically_with_backup(target,writer("fourth"),rename_over));
 assert(read(target)=="fourth"&&read(backup)=="third");
 assert(!mtb::app::save_atomically_with_backup(target,writer("fifth"),[](const fs::path&,const fs::path&){return false;}));
 assert(read(target)=="fourth"&&read(backup)=="fourth"&&read(temporary)=="stale");

 // A previous interrupted save may still be the only recoverable copy.
 assert(writer("recover me")(temporary));
 assert(mtb::app::save_atomically(target,writer("new"),rename_over));
 assert(read(temporary)=="recover me"&&read(target)=="new");

 // Interleaved saves must not write or remove each other's staging file.
 assert(mtb::app::save_atomically(target,[&](const fs::path& outer){
  if(!writer("outer")(outer))return false;
  if(!mtb::app::save_atomically(target,writer("inner"),rename_over))return false;
  return read(target)=="inner"&&read(outer)=="outer";
 },rename_over));
 assert(read(target)=="outer"&&read(temporary)=="recover me");
 for(const auto& item:fs::directory_iterator(target.parent_path()))
  assert(item.path()==target||item.path()==temporary||item.path()==backup);

 // An empty path is refused rather than writing ".tmp" in the working folder.
 assert(!mtb::app::save_atomically({},writer("x"),rename_over));
 assert(!fs::exists(".tmp"));

 fs::remove_all(base);
}
