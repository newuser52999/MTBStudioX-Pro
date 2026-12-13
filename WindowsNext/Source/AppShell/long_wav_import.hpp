#pragma once
#include "recording_placement.hpp"
#include "recording_space.hpp"
#include "recording_publish.hpp"
#include "../Core/hybrid_project_files.hpp"
#include "../Core/project_wav.hpp"
#include "timeline_mp4.hpp"
#include "../Core/windows_soundtrack.hpp"
#include <chrono>
#include <functional>

namespace mtb::app {

// Optional progress and cancellation for a running import, called on the
// import's own thread. progress(fraction) receives 0..1 across the whole job;
// returning false stops it, and the staging files are removed as on any failure.
struct ImportControl {
 std::function<bool(double)> progress;
 AvailableBytes available_bytes;
 bool report(double fraction)const{return !progress||progress(fraction);}
};
// Maps one stage's 0..1 onto its share of the whole job.
struct ImportSpan {
 const ImportControl* control=nullptr;
 double from=0,to=1;
 bool report(double fraction)const{
  return !control||control->report(from+(to-from)*(fraction<0?0:(fraction>1?1:fraction)));
 }
};

struct RecordingImport {
 std::filesystem::path project,recording;
 std::uint64_t start_ms=0,duration_ms=0;
};

inline bool recording_hash(const std::filesystem::path& file,std::string& fingerprint,ImportSpan span={}){
 std::ifstream input(file,std::ios::binary);
 if(!input)return false;
 std::error_code ec;
 const auto total=std::filesystem::file_size(file,ec);
 std::uint64_t hash=14695981039346656037ull,done=0;
 char chunk[32768];
 unsigned beat=0;
 while(input.read(chunk,sizeof(chunk))||input.gcount()){
  for(std::streamsize i=0;i<input.gcount();++i){
   hash^=static_cast<unsigned char>(chunk[i]);
   hash*=1099511628211ull;
  }
  done+=static_cast<std::uint64_t>(input.gcount());
  if(++beat%64==0&&!span.report(ec||!total?0:double(done)/double(total)))return false;
 }
 if(input.bad()||!input.eof())return false;
 char text[32]{};
 std::snprintf(text,sizeof(text),"fnv1a64:%016llx",static_cast<unsigned long long>(hash));
 fingerprint=text;
 return true;
}

// Validate all PCM in bounded chunks, including float NaNs late in a file.
// This runs in the offline importer, never on the audio render path.
inline bool inspect_recording(const std::filesystem::path& file,std::uint64_t& duration,std::string& fingerprint,
                              ImportSpan span={}){
 audio::WavStreamDecoder decoder;
 if(!decoder.open(file)||decoder.duration_ms()>86400000)return false;
 duration=decoder.duration_ms();
 const double frames=double(decoder.frames());
 const ImportSpan decoding{span.control,span.from,span.from+(span.to-span.from)*0.55};
 const ImportSpan hashing{span.control,decoding.to,span.to};
 audio::AudioStreamBuffer block(4096,decoder.channels());
 std::uint64_t pumped=0;
 unsigned blocks=0;
 while(!decoder.finished()){
  const auto decoded=decoder.pump(block);
  if(!decoded)return false;
  pumped+=decoded;
  block.reset();
  if(++blocks%64==0&&!decoding.report(frames>0?double(pumped)/frames:0))return false;
 }
 if(decoder.failed())return false;
 decoder.close();
 return recording_hash(file,fingerprint,hashing);
}
// Copies a recording into staging in chunks so a long one can report progress
// and stop part way. The destination must not exist yet.
inline bool copy_recording(const std::filesystem::path& from,const std::filesystem::path& to,
                           std::uintmax_t bytes,ImportSpan span,RecordingSpace& space){
 std::error_code ec;
 if(std::filesystem::exists(to,ec)||ec)return false;
 space.check(bytes);
 std::ifstream input(from,std::ios::binary);
 std::ofstream output(to,std::ios::binary);
 if(!input||!output)return false;
 std::vector<char> chunk(1<<20);
 std::uintmax_t done=0;
 while(input.read(chunk.data(),static_cast<std::streamsize>(chunk.size()))||input.gcount()){
  const auto got=input.gcount();
  if(static_cast<std::uintmax_t>(got)>bytes-done)return false;
  space.check(bytes-done);
  if(!output.write(chunk.data(),got))return false;
  done+=static_cast<std::uintmax_t>(got);
  if(!span.report(bytes?double(done)/double(bytes):1))return false;
 }
 output.close();
 return !input.bad()&&input.eof()&&bool(output)&&done==bytes;
}

enum class AudioPlacement { Append, AlignLastVideo, ExtractLastVideo };

// Publish a new project beside the original so existing relative assets stay
// valid. A private staging directory owns only files created by this job.
inline RecordingImport import_long_wav(const std::filesystem::path& project,const std::filesystem::path& input,
                                      AudioPlacement placement=AudioPlacement::Append,
                                      const ImportControl* control=nullptr){
 namespace fs=std::filesystem;
 namespace sm=sim_make;
 std::error_code ec;
 if(!project.is_absolute())return {};
 const bool extract=placement==AudioPlacement::ExtractLastVideo;
 if(control&&!control->report(0))return {};
 std::uintmax_t bytes=0;
 if(!extract){
  if(!input.is_absolute()||!fs::is_regular_file(input,ec)||ec)return {};
  bytes=fs::file_size(input,ec);
  if(ec||bytes<44||bytes>0xffffffffull+8)return {};
 }
 auto session=std::make_unique<sm::HybridProjectSession>();
 if(!sm::load_project_file(project,*session))return {};
 const auto target=recording_placement(session->media_timeline());
 auto start=target.append_ms;
 std::uint64_t source_in=0,span=0;
 fs::path movie;
 if(placement!=AudioPlacement::Append){
  const auto* video=target.video;
  if(!video)return {};
  start=video->start_ms;source_in=video->source_in_ms;span=video->duration_ms;
  if(extract){
   const auto* record=session->assets().find(video->asset_id);
   if(!record)return {};
   movie=timeline_mp4_path(*record,project);
   std::string digest;
   if(movie.empty()||fs::file_size(movie,ec)>128ull*1024*1024||ec||
      !recording_hash(movie,digest,{control,0,0.05})||digest!=record->content_hash)return {};
  }
 }
 // The standalone tool bypasses the editor. Check the saved timeline and
 // WAV header before staging, then validate the actual copy again below.
 if(!extract){
  audio::WavStreamDecoder header;
  if(!header.open(input)||header.duration_ms()<=source_in||
     !recording_fits(span?0:start,header.duration_ms()))return {};
 }
 std::uint64_t asset=1,clip=1;
 while(session->assets().find(asset))++asset;
 while(session->media_timeline().find(clip))++clip;
 const auto parent=project.parent_path();
 RecordingSpace space(parent,control?control->available_bytes:AvailableBytes{});
 const auto token=std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
 const auto name="MTB-Recording-"+token+".wav";
 RecordingImport result{parent/project.stem(),parent/name,start,0};
 result.project+=L" - Audio ";
 result.project+=token+".mtbx";
 const auto staging=parent/(".mtb-import-"+token);
 const auto audio_file=staging/name,document=staging/"project.mtbx";
 if(!fs::create_directory(staging,ec))return {};
 struct Cleanup {
  const fs::path& staging;
  const fs::path& audio;
  const fs::path& document;
  ~Cleanup(){
   std::error_code ignored;
   fs::remove(audio,ignored);fs::remove(document,ignored);fs::remove(staging,ignored);
  }
 } cleanup{staging,audio_file,document};
 if(extract){
  const ImportSpan extraction{control,0.05,0.3};
  if(!extraction.report(0)||!media::extract_soundtrack(movie,audio_file,source_in+span,
     [&](double fraction){return extraction.report(fraction);},
     [&](std::uint64_t remaining){space.check(remaining);})||!extraction.report(1))return {};
 }else if(!copy_recording(input,audio_file,bytes,{control,0,0.3},space))return {};
 space.check(0);
 std::string hash;
 if(!inspect_recording(audio_file,result.duration_ms,hash,{control,0.3,0.95}))return {};
 if(!span&&!recording_fits(start,result.duration_ms))return {};
 if(result.duration_ms<=source_in)return {};
 if(span)result.duration_ms=(std::min)(span,result.duration_ms-source_in);
 // Past this point the job only publishes; it is no longer worth stopping.
 if(!ImportSpan{control,0.95,0.95}.report(0))return {};
 space.check(0);
 if(!session->add_asset({asset,session->setup().engine,sm::AssetKind::Audio,"Recording "+std::to_string(asset),
                         name,hash,sm::AssetState::Imported})||
    !session->add_media_clip({clip,1,asset,sm::MediaClipKind::Audio,start,source_in,result.duration_ms,{}})||
    !sm::save_project_file(document,*session,0))return {};
 if(!recording_detail::publish(document,audio_file,result.project,result.recording,
                                recording_detail::move_new))return {};
 return result;
}
}
