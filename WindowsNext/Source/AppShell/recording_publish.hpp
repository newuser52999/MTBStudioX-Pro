#pragma once
#include "../Core/project_snapshot_names.hpp"
#include <filesystem>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace mtb::app::recording_detail {
namespace fs=std::filesystem;

inline fs::path pending_project(fs::path project){
 project+=".tmp";
 return sim_make::project_file_detail::interrupted_path(project,1);
}
inline bool move_new(const fs::path& from,const fs::path& to){
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)!=0;
}

// The document already refers to the final recording name. Expose a
// recoverable snapshot before moving the WAV so a process interruption
// between the last two renames never strands the recording by itself.
// Never overwrite a name, even if another process creates it mid-import.
template<class Move>
bool publish(const fs::path& document,const fs::path& audio,const fs::path& project,
             const fs::path& recording,Move move){
 std::error_code ec;
 const auto pending=pending_project(project);
 if(fs::exists(project,ec)||ec||fs::exists(recording,ec)||ec)return false;
 if(!move(document,pending))return false;
 if(!move(audio,recording)){
  move(pending,document);
  return false;
 }
 if(move(pending,project))return true;
 // Roll back in reverse order. If the WAV cannot be moved back, leave
 // the matching recovery document with it instead of deleting either.
 if(move(recording,audio))move(pending,document);
 return false;
}
}
