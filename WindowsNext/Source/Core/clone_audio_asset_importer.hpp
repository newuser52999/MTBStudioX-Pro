#pragma once
#include "clone_folder_layout.hpp"
#include "hybrid_project_session.hpp"
#include "audio_asset_importer.hpp"
#include "audio_waveform.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
namespace mtb::clone {
class CloneAudioAssetImporter final {
 static bool read_bounded(const std::filesystem::path& path,std::uint64_t maximum,
                          std::vector<std::uint8_t>& bytes){
  std::error_code ec;const auto size=std::filesystem::file_size(path,ec);
  if(ec||size==0U||size>maximum||size>static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()))return false;
  std::ifstream in(path,std::ios::binary);if(!in)return false;
  std::vector<std::uint8_t> candidate(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char*>(candidate.data()),static_cast<std::streamsize>(candidate.size()));
  if(!in||in.peek()!=std::char_traits<char>::eof())return false;
  bytes.swap(candidate);return true;
 }
 static bool no_links_between(const std::filesystem::path& root,const std::filesystem::path& file){
  std::error_code ec;const auto relative=file.lexically_relative(root);
  if(relative.empty()||relative.is_absolute())return false;
  auto current=root;
  for(const auto& part:relative){if(part==".."||part==".")return false;current/=part;
   const auto status=std::filesystem::symlink_status(current,ec);
   if(ec||std::filesystem::is_symlink(status))return false;
  }
  return true;
 }
public:
 static bool register_audio(sim_make::HybridProjectSession& session,const CloneFolderLayout& layout,
   const std::string& logical_name,const std::filesystem::path& source_relative,
   std::uint64_t maximum_bytes,std::uint64_t& registered_id,
   std::vector<mtb::audio::WaveformPeak>* waveform=nullptr,std::size_t waveform_buckets=512U){
  registered_id=0;
  if(waveform)waveform->clear();
  if(!session.open()||logical_name.empty()||logical_name.size()>128U||source_relative.empty()||
     source_relative.is_absolute()||maximum_bytes==0U)return false;
  const auto root=layout.source_data().lexically_normal();
  const auto source=(root/source_relative).lexically_normal();
  const auto relative=source.lexically_relative(root);
  if(relative.empty()||relative.is_absolute())return false;
  for(const auto& part:relative)if(part==".."||part==".")return false;
  std::error_code ec;
  if(!std::filesystem::is_directory(root,ec)||ec||!no_links_between(root,source)||
     !std::filesystem::is_regular_file(source,ec)||ec)return false;
  std::vector<std::uint8_t> bytes;
  if(!read_bounded(source,maximum_bytes,bytes))return false;
  const auto imported=mtb::audio::AudioAssetImporter::import_bytes(source.filename().string(),bytes);
  if(!imported)return false;
  std::vector<mtb::audio::WaveformPeak> waveform_candidate;
  if(waveform){
   const auto& decoded=imported.asset.decoded;
   const auto frames=decoded.format.channels?decoded.samples.size()/decoded.format.channels:0U;
   const mtb::audio::AudioClipView view{decoded.samples.data(),frames,decoded.format.sample_rate,decoded.format.channels};
   if(waveform_buckets==0U||!mtb::audio::AudioWaveform::generate(view,std::min(waveform_buckets,frames),waveform_candidate))return false;
  }
  const auto relative_project=(std::filesystem::path("CloneMode")/"SourceData"/relative).generic_string();
  if(relative_project.size()>512U)return false;
  std::uint64_t next=1U;
  for(const auto& record:session.assets().records()){
   if(record.relative_source==relative_project)return false;
   if(record.id>=next){if(record.id==UINT64_MAX)return false;next=record.id+1U;}
  }
  std::ostringstream hash;hash<<"fnv1a64:"<<std::hex<<std::setw(16)<<std::setfill('0')<<imported.asset.metadata.content_hash;
  sim_make::AssetRecord record;record.id=next;record.engine=session.setup().engine;
  record.kind=sim_make::AssetKind::Audio;record.logical_name=logical_name;
  record.relative_source=relative_project;record.content_hash=hash.str();
  record.state=sim_make::AssetState::Imported;
  if(!session.add_asset(record))return false;
  registered_id=next;if(waveform)waveform->swap(waveform_candidate);return true;
 }
};
} // namespace mtb::clone
