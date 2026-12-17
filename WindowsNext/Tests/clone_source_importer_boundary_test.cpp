// Copyright © 2026 MTBSTUDIOX.
// Reconstructed from the owner-supplied C++17 compatibility regression.
#include "../Source/Core/clone_source_importer.hpp"
#include <cstdio>
#include <string>
#include <vector>
using namespace mtb::clone;
int main(){
 int failures=0;
 const auto check=[&](bool ok,const char* name){if(!ok){std::fprintf(stderr,"%s\n",name);++failures;}};
 const auto file=[](const char* path){return ImportCandidate{path,1U,true,false};};
 const auto pair=[&](const char* a,const char* b,ImportError expected){
  for(const auto& paths: {std::vector<ImportCandidate>{file(a),file(b)},std::vector<ImportCandidate>{file(b),file(a)}}){
   const auto r=CloneSourceImporter::plan(paths);
   check(r.error==expected,a);
   if(expected!=ImportError::None)check(r.files.empty()&&r.total_bytes==0U,"transaction rollback");
  }
 };
 pair("assets/model","assets/model2/mesh.glb",ImportError::None);
 pair("assets/model","assets/model.glb",ImportError::None);
 pair("a/b","a/b/c",ImportError::DuplicatePath);
 pair("a/b","a/b/c/d/e",ImportError::DuplicatePath);
 pair("A/B","a/b/c",ImportError::DuplicatePath);
 pair("a\\b","a/b/c",ImportError::DuplicatePath);
 pair("a/b","a/b",ImportError::DuplicatePath);
 for(char d='0';d<='9';++d){
  for(const auto& prefix:{"COM","LPT","com","lpt"}){
   const auto name=std::string(prefix)+d;
   check(CloneSourceImporter::validate_relative_path(name)==ImportError::InvalidPathCharacter,"device name");
   check(CloneSourceImporter::validate_relative_path("dir/"+name+".txt")==ImportError::InvalidPathCharacter,"nested device");
  }
 }
 for(const auto* name:{"COM","COM10","COMA","COMX1","LPT","LPT10","LPTA","COM1x","xCOM1","assets/COM-1.txt","assets/LPT_1"})
  check(CloneSourceImporter::validate_relative_path(name)==ImportError::None,name);
 return failures?1:0;
}
