#pragma once
#include <filesystem>
#include <system_error>
#include <string>
// Settings and stage files are written through a temporary beside the target and
// then put in place, so a failure leaves the old file intact. Whatever happens,
// no temporary is left behind for the next save to trip over.
namespace mtb::app {
// write(temporary) reports whether the whole file was written; replace(temporary,
// target) puts it in place. Both are supplied by the caller so the platform's
// own replace call stays at the call site.
template<class Writer,class Replace>
bool save_atomically(const std::filesystem::path& target,Writer write,Replace replace){
 if(target.filename().empty())return false;
 std::error_code ec;
 if(!target.parent_path().empty()){
  std::filesystem::create_directories(target.parent_path(),ec);
  if(ec)return false;
 }
 // Reserve a directory atomically on the same volume. Never adopt or
 // truncate another save's temporary file, including after a crash.
 std::filesystem::path staging,temporary;
 for(unsigned slot=0;slot<64;++slot){
  staging=target;
  staging+=".save-"+std::to_string(slot);
  temporary=staging/"data.tmp";
  if(std::filesystem::create_directory(staging,ec))break;
  if(slot==63||(ec&&ec!=std::errc::file_exists))return false;
 }
 bool ok=false;
 try{ok=write(temporary);}catch(...){ok=false;}
 if(ok){
  try{ok=replace(temporary,target);}catch(...){ok=false;}
 }
 if(!ok){
  std::error_code remove_ec;
  std::filesystem::remove(temporary,remove_ec);
 }
 std::filesystem::remove(staging,ec);
 return ok;
}
// Keeps one copy of the file being replaced, for a save the user can undo.
template<class Writer,class Replace>
bool save_atomically_with_backup(const std::filesystem::path& target,Writer write,Replace replace){
 std::error_code ec;
 if(std::filesystem::exists(target,ec)&&!ec){
  auto backup=target;backup+=".bak";
  std::filesystem::copy_file(target,backup,std::filesystem::copy_options::overwrite_existing,ec);
  if(ec)return false;
 }
 return save_atomically(target,write,replace);
}
}
