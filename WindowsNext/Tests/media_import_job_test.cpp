#include "../Source/AppShell/import_outcome.hpp"
#include "../Source/Core/soundtrack_plan.hpp"
#include "../Source/AppShell/media_import_job.hpp"
#include <cassert>
#include <chrono>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>
namespace fs=std::filesystem;
namespace {
void write_wav(const fs::path& path,unsigned channels,unsigned rate,unsigned frames,unsigned bits=16){
 std::ofstream out(path,std::ios::binary);
 auto u32=[&](std::uint32_t v){out.write(reinterpret_cast<const char*>(&v),4);};
 auto u16=[&](std::uint16_t v){out.write(reinterpret_cast<const char*>(&v),2);};
 const std::uint32_t block=channels*bits/8,data=frames*block;
 out.write("RIFF",4);u32(36+data);out.write("WAVE",4);
 out.write("fmt ",4);u32(16);u16(1);u16(static_cast<std::uint16_t>(channels));u32(rate);
 u32(rate*block);u16(static_cast<std::uint16_t>(block));u16(static_cast<std::uint16_t>(bits));
 out.write("data",4);u32(data);
 std::vector<char> silence(data,0);out.write(silence.data(),static_cast<std::streamsize>(silence.size()));
}
template<class Predicate> bool wait_for(Predicate done){
 for(int i=0;i<500;++i){if(done())return true;std::this_thread::sleep_for(std::chrono::milliseconds(10));}
 return false;
}
}
int main(){
 using namespace mtb::app;
 const auto base=fs::temp_directory_path()/"mtb_media_import_job_test";
 fs::remove_all(base);fs::create_directories(base);
 const auto project=base/"Demo.mtbx";
 {std::ofstream(project)<<"saved";}
 const auto good=base/"take.wav",surround=base/"surround.wav",text=base/"notes.wav",empty=base/"empty.wav";
 write_wav(good,2,48000,48000);
 write_wav(surround,6,48000,4800);
 {std::ofstream(text)<<"this is not a riff file at all, but it is long enough to look like one";}
 {std::ofstream(empty)<<"";}
 mtb::sim_make::MediaTimeline timeline;
 const std::uintmax_t plenty=100ull*1024*1024*1024;

 // Each reason an import would fail is named before anything is copied.
 auto check=[&](LongAudioMode mode,const fs::path& project_file,const fs::path& wav,std::uintmax_t free){
  return check_long_audio(mode,project_file,timeline,wav,free).problem;
 };
 assert(check(LongAudioMode::AppendRecording,{},good,plenty).find(L"Save the project")==0);
 assert(check(LongAudioMode::AppendRecording,base/"missing.mtbx",good,plenty).find(L"Save the project")==0);
 assert(check(LongAudioMode::AppendRecording,project,{},plenty).find(L"Choose a WAV")==0);
 assert(check(LongAudioMode::AppendRecording,project,base/"take.mp3",plenty).find(L"Choose a WAV")==0);
 assert(check(LongAudioMode::AppendRecording,project,empty,plenty).find(L"empty")!=std::wstring::npos);
 assert(check(LongAudioMode::AppendRecording,project,text,plenty).find(L"cannot be played")!=std::wstring::npos);
 assert(!check(LongAudioMode::AppendRecording,project,surround,plenty).empty());
 assert(check(LongAudioMode::AppendRecording,project,good,plenty).empty());
 // Video modes need a video on the timeline.
 assert(check(LongAudioMode::SyncWavToVideo,project,good,plenty).find(L"Put a video")==0);
 assert(check(LongAudioMode::ImportMp4WithAudio,project,{},plenty).find(L"Put a video")==0);
 // Not enough room says how much is needed and how much there is.
 const auto tight=check(LongAudioMode::AppendRecording,project,good,10*1024*1024);
 assert(tight.find(L"Not enough free space")==0&&tight.find(L"MB")!=std::wstring::npos);
 assert(check_long_audio(LongAudioMode::AppendRecording,project,timeline,good,plenty).needed_bytes>fs::file_size(good));
 assert(size_text(3ull*1024*1024*1024)==L"3.0 GB"&&size_text(5ull*1024*1024)==L"5 MB");
 for(auto mode:{LongAudioMode::ImportMp4WithAudio,LongAudioMode::SyncWavToVideo,LongAudioMode::AppendRecording})
  assert(std::wstring(mode_title(mode)).size()>10);

 // The last video starts at a trim exactly equal to the WAV length.
 // The longest clip ends exactly one recording short of the timeline limit.
 {
  using namespace mtb::sim_make;
  AssetCatalog assets;
  assert(assets.add({1,EngineId::Fighting,AssetKind::Background,"Video","Media/v.mp4","v",AssetState::Imported}));
  assert(assets.add({2,EngineId::Fighting,AssetKind::Audio,"Audio","Media/a.wav","a",AssetState::Imported}));
  assert(timeline.add({1,1,1,MediaClipKind::Video,0,0,500,{}},assets));
  assert(timeline.add({2,1,1,MediaClipKind::Video,500,1000,500,{}},assets));
  assert(timeline.add({3,2,2,MediaClipKind::Audio,2000,0,86397000,{}},assets));
  assert(timeline.add({4,2,2,MediaClipKind::Audio,3000,0,500,{}},assets));
  assert(check(LongAudioMode::SyncWavToVideo,project,good,plenty).find(L"The WAV ends")==0);
  assert(check(LongAudioMode::ImportMp4WithAudio,project,{},plenty).empty());
  assert(timeline.trim(2,500,999,500,assets));
  assert(check(LongAudioMode::SyncWavToVideo,project,good,plenty).empty());
  assert(check(LongAudioMode::AppendRecording,project,good,plenty).empty());
  assert(timeline.move(3,2001,assets));
  assert(check(LongAudioMode::AppendRecording,project,good,plenty).find(L"Appending")==0);
  assert(!recording_fits(1,~std::uint64_t{0}));
 }

 // One hour of 48 kHz stereo expands to 691,200,000 PCM bytes. Include
 // the header and, when needed, one extra AAC packet. Round UP to frames.
 using mtb::media::plan_soundtrack;
 const auto hour=plan_soundtrack(3600000,48000,2,true);
 assert(hour.frames==172800000&&hour.bytes==691200000+44+4096);
 assert(plan_soundtrack(1,44100,1,false).bytes==44+45*2);
 assert(!plan_soundtrack(86400000,192000,2,false).bytes);
 assert(!plan_soundtrack(~std::uint64_t{0},48000,2,true).bytes);
 assert(!plan_soundtrack(2000,48000,6,false).bytes);
 assert(space_problem(project_reserve+hour.bytes-1,hour.bytes).find(L"1 MiB more")!=std::wstring::npos);
 assert(space_problem(project_reserve+hour.bytes,hour.bytes).empty());
 assert(space_problem(192ull*1024*1024,hour.bytes).find(L"532 MiB more")!=std::wstring::npos);
 assert(!space_problem(~std::uintmax_t{0},1).empty());
 assert(!check(LongAudioMode::ImportMp4WithAudio,project,{},project_reserve-1).empty());
 assert(check(LongAudioMode::ImportMp4WithAudio,project,{},project_reserve).empty());

 // A job reports progress, finishes once, and goes idle.
 ImportJob job;
 std::wstring error;fs::path produced;
 assert(job.take(error,produced)==ImportJob::State::Idle);
 std::atomic<bool> release{false};
 assert(job.start([&](const std::function<bool(double)>& report,std::wstring&,fs::path& out){
  report(0.25);
  while(!release)std::this_thread::sleep_for(std::chrono::milliseconds(1));
  report(0.75);
  out=base/"Demo - Audio 1.mtbx";
  return true;
 }));
 assert(wait_for([&]{return job.permille()==250;}));
 assert(job.busy()&&job.take(error,produced)==ImportJob::State::Running);
 // A second job cannot start while one runs.
 assert(!job.start([](const std::function<bool(double)>&,std::wstring&,fs::path&){return true;}));
 release=true;
 assert(wait_for([&]{return !job.busy();}));
 assert(job.take(error,produced)==ImportJob::State::Finished&&produced.filename()==L"Demo - Audio 1.mtbx");
 assert(job.permille()==1000);
 assert(job.take(error,produced)==ImportJob::State::Idle);

 // Cancelling stops the work at its next progress report.
 std::atomic<int> reports{0};
 assert(job.start([&](const std::function<bool(double)>& report,std::wstring&,fs::path&){
  for(int i=0;i<100000;++i){
   ++reports;
   if(!report(i/100000.0))return false;
   std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  return true;
 }));
 assert(wait_for([&]{return reports>5;}));
 job.cancel();
 assert(job.cancelling()||!job.busy());
 assert(wait_for([&]{return !job.busy();}));
 assert(job.take(error,produced)==ImportJob::State::Cancelled&&reports<100000);

 // A failure carries the job's own message; an exception becomes a message too.
 assert(job.start([](const std::function<bool(double)>&,std::wstring& message,fs::path&){
  message=L"The video has no sound track Windows can read.";return false;
 }));
 assert(wait_for([&]{return !job.busy();}));
 assert(job.take(error,produced)==ImportJob::State::Failed&&error.find(L"no sound track")!=std::wstring::npos);
 assert(job.start([](const std::function<bool(double)>&,std::wstring&,fs::path&)->bool{
  throw std::runtime_error("disk");
 }));
 assert(wait_for([&]{return !job.busy();}));
 assert(job.take(error,produced)==ImportJob::State::Failed&&!error.empty());

 // A low-space refusal must reach the editor as a disk error.
 assert(job.start([&](const std::function<bool(double)>&,std::wstring&,fs::path&){
  RecordingSpace space(base,[](const fs::path&){return project_reserve+1;});
  space.check(hour.bytes);
  return true;
 }));
 assert(wait_for([&]{return !job.busy();}));
 assert(job.take(error,produced)==ImportJob::State::Failed&&
        error.find(L"Not enough free space")==0&&produced.empty());

 const auto kept_video=import_stopped_text(true,false,error);
 assert(kept_video.details.find(error)!=std::wstring::npos&&
        kept_video.status.find(L"video stays")!=std::wstring::npos);
 const auto wav_failure=import_stopped_text(false,false,error);
 assert(wav_failure.details.find(error)!=std::wstring::npos&&
        wav_failure.status.find(L"unchanged")!=std::wstring::npos);

 // Destroying the window while a job runs stops the job rather than hanging.
 {
  ImportJob closing;
  assert(closing.start([](const std::function<bool(double)>& report,std::wstring&,fs::path&){
   while(report(0.5))std::this_thread::sleep_for(std::chrono::milliseconds(1));
   return false;
  }));
 }
 fs::remove_all(base);
}
