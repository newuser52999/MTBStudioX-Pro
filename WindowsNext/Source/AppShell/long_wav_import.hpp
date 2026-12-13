#pragma once
#include "../Core/hybrid_project_files.hpp"
#include "../Core/project_wav.hpp"
#include <chrono>

namespace mtb::app {

struct RecordingImport {
 std::filesystem::path project,recording;
 std::uint64_t start_ms=0,duration_ms=0;
};

// Validate all PCM in bounded chunks, including float NaNs late in a file.
// This runs in the offline importer, never on the audio render path.
inline bool inspect_recording(const std::filesystem::path& file,std::uint64_t& duration,std::string& fingerprint){
 audio::WavStreamDecoder decoder;
 if(!decoder.open(file)||decoder.duration_ms()>86400000)return false;
 duration=decoder.duration_ms();
 audio::AudioStreamBuffer block(4096,decoder.channels());
 while(!decoder.finished()){
  if(!decoder.pump(block))return false;
  block.reset();
 }
 if(decoder.failed())return false;
 decoder.close();
 std::ifstream input(file,std::ios::binary);
 if(!input)return false;
 std::uint64_t hash=14695981039346656037ull;
 char chunk[32768];
 while(input.read(chunk,sizeof(chunk))||input.gcount()){
  for(std::streamsize i=0;i<input.gcount();++i){
   hash^=static_cast<unsigned char>(chunk[i]);
   hash*=1099511628211ull;
  }
 }
 if(input.bad()||!input.eof())return false;
 char text[32]{};
 std::snprintf(text,sizeof(text),"fnv1a64:%016llx",static_cast<unsigned long long>(hash));
 fingerprint=text;
 return true;
}

// Publish a new project beside the original so existing relative assets stay
// valid. A private staging directory owns only files created by this job.
inline RecordingImport import_long_wav(const std::filesystem::path& project,const std::filesystem::path& input){
 namespace fs=std::filesystem;
 namespace sm=sim_make;
 std::error_code ec;
 if(!project.is_absolute()||!input.is_absolute()||!fs::is_regular_file(input,ec)||ec)return {};
 const auto bytes=fs::file_size(input,ec);
 if(ec||bytes<44||bytes>0xffffffffull+8)return {};
 auto session=std::make_unique<sm::HybridProjectSession>();
 if(!sm::load_project_file(project,*session))return {};
 const auto start=session->media_playback().duration_ms();
 std::uint64_t asset=1,clip=1;
 while(session->assets().find(asset))++asset;
 while(session->media_timeline().find(clip))++clip;
 const auto parent=project.parent_path();
 const auto token=std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
 const auto name="MTB-Recording-"+token+".wav";
 RecordingImport result{parent/project.stem(),parent/name,start,0};
 result.project+=L" - Audio ";
 result.project+=token+".mtbx";
 const auto staging=parent/(".mtb-import-"+token);
 const auto audio_file=staging/"input.wav",document=staging/"project.mtbx";
 if(!fs::create_directory(staging,ec))return {};
 struct Cleanup {
  const fs::path& staging;
  const fs::path& audio;
  const fs::path& document;
  const fs::path& published_audio;
  bool remove_audio=false;
  ~Cleanup(){
   std::error_code ignored;
   if(remove_audio)fs::remove(published_audio,ignored);
   fs::remove(audio,ignored);fs::remove(document,ignored);fs::remove(staging,ignored);
  }
 } cleanup{staging,audio_file,document,result.recording};
 if(!fs::copy_file(input,audio_file,fs::copy_options::none,ec)||ec||
    fs::file_size(audio_file,ec)!=bytes||ec)return {};
 std::string hash;
 if(!inspect_recording(audio_file,result.duration_ms,hash))return {};
 if(!session->add_asset({asset,session->setup().engine,sm::AssetKind::Audio,"Recording "+std::to_string(asset),
                         name,hash,sm::AssetState::Imported})||
    !session->add_media_clip({clip,1,asset,sm::MediaClipKind::Audio,start,0,result.duration_ms,{}})||
    !sm::save_project_file(document,*session,0))return {};
 // MoveFileEx without REPLACE_EXISTING cannot overwrite an existing file.
 if(!MoveFileExW(audio_file.c_str(),result.recording.c_str(),MOVEFILE_WRITE_THROUGH))return {};
 cleanup.remove_audio=true;
 if(!MoveFileExW(document.c_str(),result.project.c_str(),MOVEFILE_WRITE_THROUGH))return {};
 cleanup.remove_audio=false;
 return result;
}
}
