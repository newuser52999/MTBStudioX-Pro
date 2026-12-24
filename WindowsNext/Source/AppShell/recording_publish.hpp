#pragma once
#include "../Core/project_snapshot_names.hpp"
#include <filesystem>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <cstdio>
#endif

namespace mtb::app::recording_detail {
namespace fs=std::filesystem;

// Serialize publication and recovery for this one import. The OS releases
// the handle and removes the guard even if the process stops unexpectedly.
class PublishGuard {
#ifdef _WIN32
 HANDLE handle_;
public:
 explicit PublishGuard(const fs::path& staging)
  :handle_(CreateFileW((staging/L".publishing").c_str(),DELETE|GENERIC_WRITE,0,nullptr,
                       CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr)){}
 ~PublishGuard(){if(held())CloseHandle(handle_);}
 bool held()const{return handle_!=INVALID_HANDLE_VALUE;}
#else
 // Lock the staging directory itself. Nothing is left behind on a crash.
 int fd_;
public:
 explicit PublishGuard(const fs::path& staging)
  :fd_(::open(staging.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW)){
  if(fd_>=0&&::flock(fd_,LOCK_EX|LOCK_NB)!=0){::close(fd_);fd_=-1;}
 }
 ~PublishGuard(){if(held())::close(fd_);}
 bool held()const{return fd_>=0;}
#endif
 PublishGuard(const PublishGuard&)=delete;
 PublishGuard& operator=(const PublishGuard&)=delete;
};

inline fs::path pending_project(fs::path project){
 project+=".tmp";
 return sim_make::project_file_detail::interrupted_path(project,1);
}
inline bool move_new(const fs::path& from,const fs::path& to){
#ifdef _WIN32
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)!=0;
#else
 return ::renameat2(AT_FDCWD,from.c_str(),AT_FDCWD,to.c_str(),RENAME_NOREPLACE)==0;
#endif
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
 PublishGuard guard(audio.parent_path());
 if(!guard.held())return false;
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
