#pragma once
#include "../Core/hybrid_project_session.hpp"
#include "../Core/utf8_path.hpp"
#ifdef _WIN32
#include "../Core/windows_video_reader.hpp"
#else
#include "../Core/linux_timeline_media.hpp"
#include <chrono>
#endif
#include <fstream>
#include <cstdio>

namespace mtb::app {
// Only resolve plain filenames in the saved project directory. The importer
// deliberately uses flat names so no subdirectory can redirect a video read.
inline std::filesystem::path timeline_mp4_path(const sim_make::AssetRecord& asset,
                                               const std::filesystem::path& project){
 namespace fs=std::filesystem;
 if(!project.is_absolute()||asset.state!=sim_make::AssetState::Imported||
    asset.kind!=sim_make::AssetKind::Animation)return {};
 const auto& name=asset.relative_source;
 if(name.rfind("MTB-Video-",0)!=0||name.find_first_of("/\\:")!=std::string::npos||
    name.find('\0')!=std::string::npos||name.size()<14||name.substr(name.size()-4)!=".mp4")return {};
 auto path=project.parent_path()/mtb::utf8_path(name);
 std::error_code ec;
 if(!fs::is_regular_file(fs::symlink_status(path,ec))||ec)return {};
 return path;
}

inline bool append_mp4(sim_make::HybridProjectSession& session,std::uint64_t asset,
                       const std::filesystem::path& file){
 media::VideoMetadata info;
 if(!media::probe_timeline_video(file,info))return false;
 std::uint64_t id=1;
 while(session.media_timeline().find(id))++id;
 return session.add_media_clip({id,2,asset,sim_make::MediaClipKind::Video,
     session.media_playback().clips_end_ms(),0,info.duration_ms,{}});
}

inline bool import_mp4(sim_make::HybridProjectSession& session,
                       const std::filesystem::path& project,const std::filesystem::path& source){
 namespace fs=std::filesystem;
 std::error_code ec;
 if(!session.open()||!project.is_absolute()||!source.is_absolute()||
    !fs::is_regular_file(source,ec)||ec)return false;
 const auto size=fs::file_size(source,ec);
 if(ec||!size||size>128ull*1024*1024)return false;
 std::uint64_t id=1;
 while(session.assets().find(id))++id;
#ifdef _WIN32
 const auto tick=GetTickCount64();
#else
 const auto tick=std::chrono::steady_clock::now().time_since_epoch().count();
#endif
 const auto name="MTB-Video-"+std::to_string(id)+"-"+std::to_string(tick)+".mp4";
 const auto dest=project.parent_path()/name;
 if(!fs::copy_file(source,dest,fs::copy_options::none,ec)||ec)return false;
 struct Rollback{
  sim_make::HybridProjectSession& session;
  const fs::path& dest;
  std::uint64_t id;
  bool added=false,done=false;
  ~Rollback(){
   if(done)return;
   if(added)session.assets().remove(id);
   std::error_code ignored;fs::remove(dest,ignored);
  }
 } rollback{session,dest,id};
 if(fs::file_size(dest,ec)!=size||ec)return false;
 std::ifstream input(dest,std::ios::binary);
 if(!input)return false;
 std::uint64_t hash=14695981039346656037ull;
 char bytes[8192];
 while(input.read(bytes,sizeof bytes)||input.gcount()){
  for(std::streamsize i=0;i<input.gcount();++i){
   hash^=static_cast<unsigned char>(bytes[i]);hash*=1099511628211ull;
  }
 }
 if(input.bad()||!input.eof())return false;
 input.close();
 char digest[32]{};
 std::snprintf(digest,sizeof digest,"fnv1a64:%016llx",static_cast<unsigned long long>(hash));
 rollback.added=session.add_asset({id,session.setup().engine,sim_make::AssetKind::Animation,
    "Video "+std::to_string(id),name,digest,sim_make::AssetState::Imported});
 if(!rollback.added||!append_mp4(session,id,dest))return false;
 rollback.done=true;
 return true;
}
}
