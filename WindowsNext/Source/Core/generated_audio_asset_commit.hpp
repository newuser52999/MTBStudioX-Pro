#pragma once
#include "audio_asset_importer.hpp"
#include "hybrid_project_session.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>
namespace mtb::audio {
enum class AudioAssetCommitError : std::uint8_t {
 None, ProjectClosed, InvalidAudio, DirectoryFailed, WriteFailed, CatalogFailed
};
struct AudioAssetCommitResult {
 AudioAssetCommitError error=AudioAssetCommitError::None;
 std::uint64_t asset_id=0U;
 bool reused_existing=false;
 explicit operator bool()const noexcept{return error==AudioAssetCommitError::None&&asset_id!=0U;}
};
// Persists a validated generated WAV beneath the active project and registers
// it in the same AssetCatalog used by the four specialist engines.
class GeneratedAudioAssetCommit final {
public:
 static AudioAssetCommitResult commit(
   sim_make::HybridProjectSession& project,const std::filesystem::path& project_root,
   const std::string& logical_name,const std::vector<std::uint8_t>& wav_bytes) noexcept {
  AudioAssetCommitResult result;
  if(!project.open()){result.error=AudioAssetCommitError::ProjectClosed;return result;}
  const auto imported=AudioAssetImporter::import_bytes("generated.wav",wav_bytes);
  if(!imported||imported.asset.metadata.codec!=AudioCodec::WavPcm||
     imported.asset.metadata.sample_rate!=24000U||imported.asset.metadata.channels!=1U||
     imported.asset.metadata.frame_count==0U){
   result.error=AudioAssetCommitError::InvalidAudio;return result;
  }
  const auto hash=hex(imported.asset.metadata.content_hash);
  for(const auto& item:project.assets().records()){
   if(item.kind==sim_make::AssetKind::Audio&&item.state==sim_make::AssetState::Imported&&item.content_hash==hash){
    result.asset_id=item.id;result.reused_existing=true;return result;
   }
  }
  if(logical_name.empty()||logical_name.size()>128U||project_root.empty()){
   result.error=AudioAssetCommitError::DirectoryFailed;return result;
  }
  try{
   const auto relative=std::string("Assets/Audio/generated_")+hash+".wav";
   const auto destination=(project_root/relative).lexically_normal();
   if(!inside(project_root.lexically_normal(),destination)){
    result.error=AudioAssetCommitError::DirectoryFailed;return result;
   }
   std::error_code ec;
   std::filesystem::create_directories(destination.parent_path(),ec);
   if(ec){result.error=AudioAssetCommitError::DirectoryFailed;return result;}
   if(std::filesystem::exists(destination,ec)||ec){
    result.error=AudioAssetCommitError::WriteFailed;return result;
   }
   auto temporary=destination;temporary+= ".partial";
   if(std::filesystem::exists(temporary,ec)||ec){
    result.error=AudioAssetCommitError::WriteFailed;return result;
   }
   {
    std::ofstream out(temporary,std::ios::binary|std::ios::out);
    if(!out){result.error=AudioAssetCommitError::WriteFailed;return result;}
    out.write(reinterpret_cast<const char*>(wav_bytes.data()),static_cast<std::streamsize>(wav_bytes.size()));
    out.flush();
    if(!out){out.close();std::filesystem::remove(temporary,ec);result.error=AudioAssetCommitError::WriteFailed;return result;}
   }
   std::filesystem::rename(temporary,destination,ec);
   if(ec){std::filesystem::remove(temporary,ec);result.error=AudioAssetCommitError::WriteFailed;return result;}
   std::uint64_t id=1U;
   for(const auto& item:project.assets().records())if(item.id>=id)id=item.id+1U;
   sim_make::AssetRecord record{id,project.setup().engine,sim_make::AssetKind::Audio,
     logical_name,relative,hash,sim_make::AssetState::Imported};
   if(!project.assets().add(record)){
    std::filesystem::remove(destination,ec);
    result.error=AudioAssetCommitError::CatalogFailed;return result;
   }
   result.asset_id=id;
   return result;
  }catch(...){result.error=AudioAssetCommitError::WriteFailed;return result;}
 }
private:
 static std::string hex(std::uint64_t value){
  std::ostringstream out;out<<std::hex<<std::setfill('0')<<std::setw(16)<<value;return out.str();
 }
 static bool inside(const std::filesystem::path& base,const std::filesystem::path& path){
  auto i=base.begin(),j=path.begin();for(;i!=base.end();++i,++j)if(j==path.end()||*i!=*j)return false;return true;
 }
};
} // namespace mtb::audio
