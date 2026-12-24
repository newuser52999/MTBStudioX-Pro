#pragma once
#include "recording_io.hpp"
#include "../Core/utf8_path.hpp"
#include "recording_publish.hpp"
#include "../Core/hybrid_project_files.hpp"
#include "../Core/project_wav.hpp"
#include <memory>

namespace mtb::app::recording_detail {
inline bool ordinary_path(const fs::path& path,bool directory){
#ifdef _WIN32
 const auto attrs=GetFileAttributesW(path.c_str());
 return attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&FILE_ATTRIBUTE_REPARSE_POINT)&&
        bool(attrs&FILE_ATTRIBUTE_DIRECTORY)==directory;
#else
 std::error_code ec;
 const auto status=fs::symlink_status(path,ec);
 return !ec&&(directory?fs::is_directory(status):fs::is_regular_file(status));
#endif
}

inline bool matches_snapshot(const fs::path& pending,const fs::path& staged,const std::string& name){
 auto candidate=std::make_unique<sim_make::HybridProjectSession>();
 if(!sim_make::load_project_file(pending,*candidate))return false;
 const audio::TimelineWavRanges ranges(candidate->media_timeline());
 for(const auto& asset:candidate->assets().records()){
  if(asset.relative_source!=name||asset.state!=sim_make::AssetState::Imported)continue;
  const auto required=ranges.required_ms(asset);
  std::string actual;
  if(!required||!audio::covers_wav_range(staged,required)||
     !recording_hash(staged,actual)||actual!=asset.content_hash)return false;
  return true;
 }
 return false;
}

// Only repair the gap between publishing the recovery snapshot and moving
// its WAV. Never take a path from project contents or scan unrelated folders.
template<class Loader>
bool restore_recording(const fs::path& pending,const fs::path& project,Loader& load){
 if(!pending.is_absolute()||pending_project(project)!=pending||project.extension()!=".mtbx")return false;
 const auto stem=mtb::path_utf8(project.stem());
 const std::string marker=" - Audio ";
 const auto pos=stem.rfind(marker);
 if(!pos||pos==std::string::npos)return false;
 const auto token=stem.substr(pos+marker.size());
 if(token.empty()||token.size()>20||token.find_first_not_of("0123456789")!=std::string::npos)return false;
 const auto parent=project.parent_path();
 const auto staging=parent/(".mtb-import-"+token);
 const fs::path name="MTB-Recording-"+token+".wav";
 const auto staged=staging/name,destination=parent/name;
 std::error_code ec;
 if(fs::exists(project,ec)||ec||fs::exists(destination,ec)||ec||
    !ordinary_path(pending,false)||!ordinary_path(staging,true)||!ordinary_path(staged,false))return false;

 {
  PublishGuard guard(staging);
  if(!guard.held()||!matches_snapshot(pending,staged,mtb::path_utf8(name)))return false;
  if(!move_new(staged,destination))return false;
  // Keep the snapshot available for Save As. Roll back if a different
  // asset prevents the complete project from loading.
  struct Undo {
   const fs::path& from;
   const fs::path& to;
   bool active=true;
   ~Undo(){if(active)move_new(from,to);}
  } rollback{destination,staged};
  if(!load(pending))return false;
  rollback.active=false;
 }
#ifdef _WIN32
 RemoveDirectoryW(staging.c_str());
#else
 ::rmdir(staging.c_str());
#endif
 return true;
}
}
