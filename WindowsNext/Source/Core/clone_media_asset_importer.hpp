#pragma once
#include "clone_folder_layout.hpp"
#include "hybrid_project_session.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
namespace mtb::clone {
// Registers an already-staged Clone Mode media file with the active project.
// It never copies, renames, overwrites, or follows symlink/reparse components.
class CloneMediaAssetImporter final {
 static bool allowed_extension(sim_make::AssetKind kind,const std::filesystem::path& path){
  auto ext=path.extension().string();
  for(char& c:ext)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
  if(kind==sim_make::AssetKind::Video)return ext==".mp4"||ext==".mov"||ext==".mkv"||ext==".webm";
  if(kind==sim_make::AssetKind::Image)return ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".bmp"||ext==".tif"||ext==".tiff";
  return false;
 }
 static bool no_links_between(const std::filesystem::path& root,const std::filesystem::path& file){
  std::error_code ec;auto relative=file.lexically_relative(root);
  if(relative.empty()||relative.is_absolute())return false;
  auto current=root;
  for(const auto& part:relative){if(part==".."||part==".")return false;current/=part;
   const auto status=std::filesystem::symlink_status(current,ec);
   if(ec||std::filesystem::is_symlink(status))return false;
  }
  return true;
 }
 static bool hash_file(const std::filesystem::path& path,std::string& hash,std::uint64_t max_bytes){
  std::ifstream in(path,std::ios::binary);if(!in)return false;
  std::uint64_t value=14695981039346656037ull,total=0;
  std::array<char,65536> buffer{};
  while(in){in.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));const auto n=in.gcount();
   if(n<0||static_cast<std::uint64_t>(n)>max_bytes-total)return false;
   total+=static_cast<std::uint64_t>(n);
   for(std::streamsize i=0;i<n;++i){value^=static_cast<unsigned char>(buffer[static_cast<std::size_t>(i)]);value*=1099511628211ull;}
  }
  if(!in.eof()||total==0)return false;
  char text[32]{};std::snprintf(text,sizeof(text),"fnv1a64:%016llx",static_cast<unsigned long long>(value));
  hash=text;return true;
 }
public:
 static bool register_media(sim_make::HybridProjectSession& session,const CloneFolderLayout& layout,
   sim_make::AssetKind kind,const std::string& logical_name,const std::filesystem::path& source_relative,
   std::uint64_t maximum_bytes,std::uint64_t& registered_id){
  registered_id=0;
  if(!session.open()||logical_name.empty()||logical_name.size()>128U||
     source_relative.empty()||source_relative.is_absolute()||maximum_bytes==0U||
     (kind!=sim_make::AssetKind::Video&&kind!=sim_make::AssetKind::Image))return false;
  const auto source_root=layout.source_data().lexically_normal();
  const auto source=(source_root/source_relative).lexically_normal();
  const auto rel=source.lexically_relative(source_root);
  if(rel.empty()||rel.is_absolute())return false;
  for(const auto& part:rel)if(part==".."||part==".")return false;
  if(!allowed_extension(kind,source))return false;
  std::error_code ec;
  if(!std::filesystem::is_directory(source_root,ec)||ec||!no_links_between(source_root,source)||
     !std::filesystem::is_regular_file(source,ec)||ec)return false;
  const auto size=std::filesystem::file_size(source,ec);
  if(ec||size==0U||size>maximum_bytes)return false;
  std::string hash;if(!hash_file(source,hash,maximum_bytes))return false;
  const auto project_root=layout.working_data().parent_path().parent_path().parent_path();
  const auto relative_project=(std::filesystem::path("CloneMode")/"SourceData"/rel).generic_string();
  if(relative_project.size()>512U)return false;
  std::uint64_t next=1U;
  for(const auto& record:session.assets().records()){
   if(record.relative_source==relative_project)return false;
   if(record.id>=next){if(record.id==UINT64_MAX)return false;next=record.id+1U;}
  }
  sim_make::AssetRecord record;record.id=next;record.engine=session.setup().engine;
  record.kind=kind;record.logical_name=logical_name;record.relative_source=relative_project;
  record.content_hash=hash;record.state=sim_make::AssetState::Imported;
  if(!session.add_asset(record))return false;
  registered_id=next;return true;
 }
};
} // namespace mtb::clone
