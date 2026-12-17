#pragma once
#include "clone_folder_layout.hpp"
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>
namespace mtb::clone {
enum class RecoveryFindingKind { IncompleteFrameStaging, InvalidFrameSequence, MissingFrame, InvalidManifest, UnsafeEntry };
struct RecoveryFinding { RecoveryFindingKind kind{}; std::filesystem::path relative_path; std::string detail; std::size_t reusable_frames=0U; };
struct RecoveryScanResult {
 bool completed=false;
 std::vector<RecoveryFinding> findings;
 std::size_t valid_sequences=0U;
};
// Read-only recovery scan. It never deletes, renames, repairs, or overwrites
// user data; callers decide what to recover after reviewing the report.
class CloneRecoveryManager final {
 static bool safe_regular_file(const std::filesystem::path& root,const std::filesystem::path& file){
  const auto rel=file.lexically_relative(root);
  if(rel.empty()||rel.is_absolute())return false;
  std::error_code ec;auto current=root;
  for(const auto& part:rel){if(part==".."||part==".")return false;current/=part;
   const auto status=std::filesystem::symlink_status(current,ec);
   if(ec||std::filesystem::is_symlink(status))return false;
  }
  return std::filesystem::is_regular_file(file,ec)&&!ec;
 }
 static bool valid_jpeg(const std::filesystem::path& root,const std::filesystem::path& file){
  if(!safe_regular_file(root,file))return false;
  std::error_code ec;const auto size=std::filesystem::file_size(file,ec);
  if(ec||size<4U||size>64U*1024U*1024U)return false;
  std::ifstream in(file,std::ios::binary);if(!in)return false;
  unsigned char sig[2]{},tail[2]{};in.read(reinterpret_cast<char*>(sig),2);
  in.seekg(-2,std::ios::end);in.read(reinterpret_cast<char*>(tail),2);
  return in&&sig[0]==0xFF&&sig[1]==0xD8&&tail[0]==0xFF&&tail[1]==0xD9;
 }
 static void add(RecoveryScanResult& out,RecoveryFindingKind kind,
                 const std::filesystem::path& root,const std::filesystem::path& path,
                 const std::string& detail,std::size_t reusable=0U){
  out.findings.push_back({kind,path.lexically_relative(root),detail,reusable});
 }
public:
 static RecoveryScanResult scan(const CloneFolderLayout& layout) noexcept {
  RecoveryScanResult out;
  try{
   const auto root=layout.working_data().lexically_normal();
   std::error_code ec;
   if(!std::filesystem::exists(root,ec)){out.completed=!ec;return out;}
   if(ec||!std::filesystem::is_directory(root,ec)||ec)return out;
   for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::none,ec),end;!ec&&it!=end;it.increment(ec)){
    const auto entry=it->path();
    const auto status=it->symlink_status(ec);if(ec)break;
    if(std::filesystem::is_symlink(status)){
     add(out,RecoveryFindingKind::UnsafeEntry,root,entry,"Symbolic link not followed");it.disable_recursion_pending();continue;
    }
    if(entry.extension()==".staging"&&std::filesystem::is_directory(status)){
     std::size_t reusable=0U;
     for(;reusable<10000U;++reusable){
      char name[32]{};std::snprintf(name,sizeof(name),"frame_%08zu.jpg",reusable);
      if(!valid_jpeg(root,entry/name))break;
     }
     add(out,RecoveryFindingKind::IncompleteFrameStaging,root,entry,
         "Interrupted staging directory; valid contiguous frames available for manual resume review",reusable);
     it.disable_recursion_pending();continue;
    }
    if(!std::filesystem::is_directory(status))continue;
    const auto manifest=entry/"frames.txt";
    if(!safe_regular_file(root,manifest)){
     add(out,RecoveryFindingKind::InvalidManifest,root,manifest,"Frame manifest missing or unsafe");continue;
    }
    std::ifstream in(manifest);std::string magic,key;unsigned version=0,fps=0;std::size_t count=0;
    if(!(in>>magic>>version)||magic!="MTB_FRAME_SEQUENCE"||(version!=1U&&version!=2U)||
       !(in>>key>>fps)||key!="FPS"||fps==0U||fps>60U||
       !(in>>key>>count)||key!="COUNT"||count==0U||count>10000U){
     add(out,RecoveryFindingKind::InvalidManifest,root,manifest,"Unsupported or malformed frame manifest");continue;
    }
    bool valid=true;std::uint64_t previous_pts=0U;
    for(std::size_t i=0;i<count;++i){
     std::size_t index=0;std::string timestamp;
     if(!(in>>index>>timestamp)||index!=i){valid=false;break;}
     if(version==2U){
      try{const auto pts=std::stoull(timestamp);if(i==0U&&pts!=0U){valid=false;break;}
       if(i>0U&&pts<=previous_pts){valid=false;break;}previous_pts=pts;
      }catch(...){valid=false;break;}
     }
     char name[32]{};std::snprintf(name,sizeof(name),"frame_%08zu.jpg",i);
     if(!valid_jpeg(root,entry/name)){add(out,RecoveryFindingKind::MissingFrame,root,entry/name,"Frame missing or JPEG signature invalid");valid=false;break;}
    }
    std::string trailing;if(valid&&(in>>trailing))valid=false;
    if(valid)++out.valid_sequences;
    else add(out,RecoveryFindingKind::InvalidFrameSequence,root,entry,"Frame sequence is incomplete or inconsistent");
   }
   out.completed=!ec;
  }catch(...){out.completed=false;}
  return out;
 }
 static bool write_report(const CloneFolderLayout& layout,const RecoveryScanResult& scan,
                          const std::string& filename="recovery_report.txt") noexcept {
  if(!scan.completed||filename.empty()||filename.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-." )!=std::string::npos)return false;
  try{
   const auto directory=layout.reports();std::error_code ec;
   std::filesystem::create_directories(directory,ec);if(ec)return false;
   const auto target=directory/filename;
   if(std::filesystem::exists(target,ec)||ec)return false;
   const auto staging=directory/(filename+".staging");
   if(std::filesystem::exists(staging,ec)||ec)return false;
   {std::ofstream out(staging,std::ios::out|std::ios::trunc);if(!out)return false;
    out<<"MTB_CLONE_RECOVERY 1\nVALID_SEQUENCES "<<scan.valid_sequences<<"\nFINDINGS "<<scan.findings.size()<<"\n";
    for(const auto& f:scan.findings)out<<static_cast<unsigned>(f.kind)<<' '<<f.relative_path.generic_string()<<' '<<f.reusable_frames<<' '<<f.detail<<"\n";
    out.flush();if(!out){std::filesystem::remove(staging,ec);return false;}}
   std::filesystem::rename(staging,target,ec);if(ec){std::filesystem::remove(staging,ec);return false;}return true;
  }catch(...){return false;}
 }
};
} // namespace mtb::clone
