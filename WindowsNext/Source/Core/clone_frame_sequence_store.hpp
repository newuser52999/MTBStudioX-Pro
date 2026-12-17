#pragma once
#include "clone_ffmpeg_video_provider.hpp"
#include "clone_folder_layout.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>
namespace mtb::clone {
enum class FrameStoreError { None, InvalidInput, DirectoryFailed, DestinationExists, WriteFailed };
struct FrameStoreResult {
 FrameStoreError error=FrameStoreError::None;
 std::filesystem::path relative_directory;
 std::size_t frame_count=0U;
 explicit operator bool()const noexcept{return error==FrameStoreError::None&&frame_count>0U;}
};
// Writes a complete numbered frame sequence to the isolated WorkingData tree.
// Never overwrites an existing sequence. Timestamps are represented by
// frame_index / frames_per_second; this is a constant-rate extraction timeline.
class CloneFrameSequenceStore final {
 static std::uint64_t timestamp_for(const std::vector<FfmpegVideoProvider::ExtractedVideoFrame>& frames,std::size_t index,std::uint32_t fps){
  bool supplied=false;for(const auto& frame:frames)if(frame.presentation_timestamp_ms!=0U){supplied=true;break;}
  return supplied?frames[index].presentation_timestamp_ms:(static_cast<std::uint64_t>(index)*1000U)/fps;
 }
public:
 static FrameStoreResult resume(const CloneFolderLayout& layout,
   const std::string& sequence_id,std::uint32_t frames_per_second,
   const std::vector<FfmpegVideoProvider::ExtractedVideoFrame>& frames) noexcept {
  FrameStoreResult result;
  if(sequence_id.empty()||sequence_id.size()>64U||frames_per_second==0U||
     frames_per_second>60U||frames.empty()||frames.size()>10000U){
   result.error=FrameStoreError::InvalidInput;return result;
  }
  for(char c:sequence_id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
     (c>='0'&&c<='9')||c=='_'||c=='-')){result.error=FrameStoreError::InvalidInput;return result;}
  for(std::size_t i=0;i<frames.size();++i){
   const auto& b=frames[i].jpeg_bytes;
   if(frames[i].frame_index!=i||b.size()<4U||b[0]!=std::byte{0xFF}||
      b[1]!=std::byte{0xD8}||b[b.size()-2U]!=std::byte{0xFF}||b.back()!=std::byte{0xD9}){
    result.error=FrameStoreError::InvalidInput;return result;
   }
  }
  try{
   const auto base=layout.working_data().lexically_normal();
   const auto staging=base/(sequence_id+".staging");
   const auto destination=base/"Frames"/sequence_id;
   std::error_code ec;
   const auto staging_status=std::filesystem::symlink_status(staging,ec);
   if(ec||std::filesystem::is_symlink(staging_status)||!std::filesystem::is_directory(staging_status)||
      std::filesystem::exists(destination,ec)||ec){result.error=FrameStoreError::DestinationExists;return result;}
   // Refuse unknown entries, links, manifests, and non-contiguous frame names.
   std::size_t existing=0U;
   for(;existing<frames.size();++existing){
    char name[32]{};std::snprintf(name,sizeof(name),"frame_%08zu.jpg",existing);
    const auto file=staging/name;
    const auto file_status=std::filesystem::symlink_status(file,ec);
    if(ec==std::errc::no_such_file_or_directory){ec.clear();break;}
    if(ec||std::filesystem::is_symlink(file_status)||!std::filesystem::is_regular_file(file_status)){result.error=FrameStoreError::InvalidInput;return result;}
    std::ifstream in(file,std::ios::binary);
    const auto& expected=frames[existing].jpeg_bytes;
    std::vector<char> actual(expected.size());
    in.read(actual.data(),static_cast<std::streamsize>(actual.size()));
    if(!in||in.peek()!=std::char_traits<char>::eof()||
       !std::equal(actual.begin(),actual.end(),reinterpret_cast<const char*>(expected.data()))){
     result.error=FrameStoreError::InvalidInput;return result;
    }
   }
   for(const auto& entry:std::filesystem::directory_iterator(staging,ec)){
    if(ec){result.error=FrameStoreError::WriteFailed;return result;}
    const auto name=entry.path().filename().string();
    if(name=="frames.txt"||name=="frames.txt.staging"){result.error=FrameStoreError::DestinationExists;return result;}
    if(name.size()!=18U||name.substr(0,6)!="frame_"||name.substr(14)!=".jpg"){result.error=FrameStoreError::InvalidInput;return result;}
    const auto status=entry.symlink_status(ec);
    if(ec||std::filesystem::is_symlink(status)||!std::filesystem::is_regular_file(status)){result.error=FrameStoreError::InvalidInput;return result;}
    const auto digits=name.substr(6,8);
    if(!std::all_of(digits.begin(),digits.end(),[](char c){return c>='0'&&c<='9';})){result.error=FrameStoreError::InvalidInput;return result;}
    const auto index=static_cast<std::size_t>(std::stoul(digits));
    if(index>=existing){result.error=FrameStoreError::InvalidInput;return result;}
   }
   if(ec){result.error=FrameStoreError::WriteFailed;return result;}
   for(std::size_t i=existing;i<frames.size();++i){
    char name[32]{};std::snprintf(name,sizeof(name),"frame_%08zu.jpg",i);
    std::ofstream out(staging/name,std::ios::binary|std::ios::out);
    if(!out){result.error=FrameStoreError::WriteFailed;return result;}
    const auto& bytes=frames[i].jpeg_bytes;
    out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    out.flush();if(!out){result.error=FrameStoreError::WriteFailed;return result;}
   }
   const auto manifest_path=staging/"frames.txt";
   if(std::filesystem::exists(manifest_path,ec)||ec){result.error=FrameStoreError::DestinationExists;return result;}
   {std::ofstream manifest(manifest_path,std::ios::out|std::ios::trunc);
    if(!manifest){result.error=FrameStoreError::WriteFailed;return result;}
    manifest<<"MTB_FRAME_SEQUENCE 2\nFPS "<<frames_per_second<<"\nCOUNT "<<frames.size()<<"\n";
    for(const auto& frame:frames)manifest<<frame.frame_index<<' '<<timestamp_for(frames,static_cast<std::size_t>(frame.frame_index),frames_per_second)<<"\n";
    manifest.flush();if(!manifest){result.error=FrameStoreError::WriteFailed;return result;}}
   std::filesystem::create_directories(destination.parent_path(),ec);
   if(ec){result.error=FrameStoreError::DirectoryFailed;return result;}
   std::filesystem::rename(staging,destination,ec);
   if(ec){result.error=FrameStoreError::WriteFailed;return result;}
   result.relative_directory=std::filesystem::path("Frames")/sequence_id;
   result.frame_count=frames.size();return result;
  }catch(...){result.error=FrameStoreError::WriteFailed;return result;}
 }
 static FrameStoreResult write(const CloneFolderLayout& layout,
   const std::string& sequence_id,std::uint32_t frames_per_second,
   const std::vector<FfmpegVideoProvider::ExtractedVideoFrame>& frames) noexcept {
  FrameStoreResult result;
  if(sequence_id.empty()||sequence_id.size()>64U||frames_per_second==0U||
     frames_per_second>60U||frames.empty()||frames.size()>10000U){
   result.error=FrameStoreError::InvalidInput;return result;
  }
  for(char c:sequence_id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
     (c>='0'&&c<='9')||c=='_'||c=='-')){result.error=FrameStoreError::InvalidInput;return result;}
  for(std::size_t i=0;i<frames.size();++i){
   const auto& b=frames[i].jpeg_bytes;
   if(frames[i].frame_index!=i||b.size()<4U||b[0]!=std::byte{0xFF}||
      b[1]!=std::byte{0xD8}||b[b.size()-2U]!=std::byte{0xFF}||b.back()!=std::byte{0xD9}){
    result.error=FrameStoreError::InvalidInput;return result;
   }
  }
  try{
   const auto relative=std::filesystem::path("Frames")/sequence_id;
   const auto base=layout.working_data().lexically_normal();
   const auto destination=(base/relative).lexically_normal();
   auto a=base.begin(),b=destination.begin();
   for(;a!=base.end();++a,++b)if(b==destination.end()||*a!=*b){result.error=FrameStoreError::DirectoryFailed;return result;}
   std::error_code ec;
   std::filesystem::create_directories(base/"Frames",ec);if(ec){result.error=FrameStoreError::DirectoryFailed;return result;}
   if(std::filesystem::exists(destination,ec)||ec){result.error=FrameStoreError::DestinationExists;return result;}
   const auto staging=base/(sequence_id+".staging");
   if(std::filesystem::exists(staging,ec)||ec){result.error=FrameStoreError::DestinationExists;return result;}
   if(!std::filesystem::create_directory(staging,ec)||ec){result.error=FrameStoreError::DirectoryFailed;return result;}
   bool ok=true;
   for(std::size_t i=0;i<frames.size()&&ok;++i){
    char name[32]{};std::snprintf(name,sizeof(name),"frame_%08zu.jpg",i);
    std::ofstream out(staging/name,std::ios::binary|std::ios::out);
    if(!out){ok=false;break;}
    const auto& bytes=frames[i].jpeg_bytes;
    out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    out.flush();if(!out)ok=false;
   }
   if(ok){
    std::ofstream manifest(staging/"frames.txt",std::ios::out|std::ios::trunc);
    if(!manifest)ok=false;
    else {manifest<<"MTB_FRAME_SEQUENCE 2\nFPS "<<frames_per_second<<"\nCOUNT "<<frames.size()<<"\n";
     for(const auto& frame:frames)manifest<<frame.frame_index<<' '<<frame.presentation_timestamp_ms<<"\n";
     manifest.flush();if(!manifest)ok=false;}
   }
   if(!ok){std::filesystem::remove_all(staging,ec);result.error=FrameStoreError::WriteFailed;return result;}
   std::filesystem::rename(staging,destination,ec);
   if(ec){std::filesystem::remove_all(staging,ec);result.error=FrameStoreError::WriteFailed;return result;}
   result.relative_directory=relative;result.frame_count=frames.size();return result;
  }catch(...){result.error=FrameStoreError::WriteFailed;return result;}
 }
};
} // namespace mtb::clone
