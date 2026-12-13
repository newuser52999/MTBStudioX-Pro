#pragma once
// Long imports run off the window's thread: the window starts one, polls it on
// a timer for progress, and can stop it. Before a job starts, the common
// reasons it would fail are checked here so the message can say which one.
#include "recording_placement.hpp"
#include "../Core/wav_stream_decoder.hpp"
#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace mtb::app {
enum class LongAudioMode { ImportMp4WithAudio, SyncWavToVideo, AppendRecording };

struct ImportCheck {
 std::wstring problem;   // empty when the import can go ahead
 std::uint64_t needed_bytes=0;
};
inline std::wstring size_text(std::uintmax_t bytes){
 const double mib=double(bytes)/(1024.0*1024.0);
 wchar_t text[48]{};
 if(mib>=1024.0)swprintf(text,48,L"%.1f GB",mib/1024.0);
 else swprintf(text,48,L"%.0f MB",mib<1?1.0:mib);
 return text;
}
// What would stop this import, in the words the window shows. The project
// must already be saved: the importer works from the file, not the window.
inline ImportCheck check_long_audio(LongAudioMode mode,const std::filesystem::path& project,
                                    const sim_make::MediaTimeline& timeline,
                                    const std::filesystem::path& recording,
                                    std::uintmax_t free_bytes){
 namespace fs=std::filesystem;
 std::error_code ec;
 if(project.empty()||!project.is_absolute()||!fs::is_regular_file(project,ec)||ec)
  return {L"Save the project first. Long audio is added to a copy of the saved project."};
 const auto target=recording_placement(timeline);
 if(mode!=LongAudioMode::AppendRecording){
  const auto* video=target.video;
  if(!video)return {L"Put a video on the timeline first with Import MP4, then save the project."};
 }
 std::uint64_t needed=0;
 if(mode!=LongAudioMode::ImportMp4WithAudio){
  if(recording.empty())return {L"Choose a WAV recording."};
  auto extension=recording.extension().wstring();
  for(auto& c:extension)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
  if(extension!=L".wav")return {L"Choose a WAV recording. Other formats can be converted to WAV first."};
  const auto bytes=fs::file_size(recording,ec);
  if(ec)return {L"That recording could not be opened."};
  if(bytes<44)return {L"That WAV file is empty."};
  if(bytes>0xffffffffull+8)return {L"That WAV is larger than the 4 GB a standard WAV file can hold. Split it or save it as RF64-free WAV parts."};
  audio::WavStreamDecoder decoder;
  if(!decoder.open(recording))
   return {L"That WAV cannot be played on the timeline. Use mono or stereo PCM (8, 16, 24 or 32 bit) or 32-bit float, 8 to 192 kHz."};
  if(decoder.channels()<1||decoder.channels()>2)return {L"Only mono and stereo recordings are supported."};
  if(decoder.duration_ms()>86400000)return {L"Recordings longer than 24 hours are not supported."};
  if(mode==LongAudioMode::AppendRecording&&!recording_fits(target.append_ms,decoder.duration_ms()))
   return {L"Appending this recording would exceed the 24-hour timeline. Shorten the recording or the timeline first."};
  if(mode==LongAudioMode::SyncWavToVideo&&decoder.duration_ms()<=target.video->source_in_ms)
   return {L"The WAV ends before the first usable sample of the last video clip. Choose a longer recording or adjust the last video's trim."};
  needed=bytes;
 }else needed=128ull*1024*1024; // extraction writes up to the length of the video's sound
 // The copy is staged and then published beside the project, so room for it
 // once plus a margin is enough.
 const std::uint64_t margin=64ull*1024*1024;
 if(free_bytes<needed+margin)
  return {L"Not enough free space beside the project: "+size_text(needed+margin)+L" is needed and "+
          size_text(free_bytes)+L" is free.",needed+margin};
 return {L"",needed+margin};
}
inline const wchar_t* mode_title(LongAudioMode mode){
 switch(mode){
  case LongAudioMode::ImportMp4WithAudio:return L"Import MP4 with audio";
  case LongAudioMode::SyncWavToVideo:return L"Synchronize external WAV with video";
  case LongAudioMode::AppendRecording:return L"Append long audio recording";
 }
 return L"";
}

// One import at a time, on its own thread.
class ImportJob {
public:
 enum class State { Idle, Running, Finished, Failed, Cancelled };
 // work(report, error, produced): report(fraction) returns false once the job
 // has been asked to stop. Return true when the import is complete.
 using Work=std::function<bool(const std::function<bool(double)>& report,std::wstring& error,
                                std::filesystem::path& produced)>;
private:
 std::thread worker_;
 std::atomic<bool> running_{false},stop_{false};
 std::atomic<int> permille_{0};
 std::mutex mutex_;
 State outcome_=State::Idle;
 std::wstring error_;
 std::filesystem::path produced_;
 void join(){if(worker_.joinable())worker_.join();}
public:
 ImportJob()=default;
 ImportJob(const ImportJob&)=delete;
 ImportJob& operator=(const ImportJob&)=delete;
 ~ImportJob(){stop_=true;join();}
 bool busy()const{return running_;}
 int permille()const{return permille_;}
 void cancel(){stop_=true;}
 bool cancelling()const{return running_&&stop_;}
 bool start(Work work){
  if(running_||!work)return false;
  join();
  {std::lock_guard<std::mutex> lock(mutex_);outcome_=State::Running;error_.clear();produced_.clear();}
  stop_=false;permille_=0;running_=true;
  try{
   worker_=std::thread([this,work=std::move(work)]{
    std::wstring error;std::filesystem::path produced;
    bool ok=false;
    const std::function<bool(double)> report=[this](double fraction){
     const int value=int(fraction*1000+0.5);
     permille_=value<0?0:(value>1000?1000:value);
     return !stop_.load();
    };
    try{ok=work(report,error,produced);}
    catch(const std::exception&){ok=false;if(error.empty())error=L"The import stopped because of an unexpected error.";}
    catch(...){ok=false;if(error.empty())error=L"The import stopped because of an unexpected error.";}
    {
     std::lock_guard<std::mutex> lock(mutex_);
     if(ok){outcome_=State::Finished;produced_=produced;permille_=1000;}
     else if(stop_){outcome_=State::Cancelled;}
     else{outcome_=State::Failed;error_=error;}
    }
    running_=false;
   });
  }catch(...){
   running_=false;
   std::lock_guard<std::mutex> lock(mutex_);outcome_=State::Failed;error_=L"The import could not start.";
   return false;
  }
  return true;
 }
 // Reports the outcome once, after the job has stopped, then goes idle.
 State take(std::wstring& error,std::filesystem::path& produced){
  if(running_)return State::Running;
  join();
  std::lock_guard<std::mutex> lock(mutex_);
  const auto outcome=outcome_;
  if(outcome==State::Idle||outcome==State::Running)return State::Idle;
  error=error_;produced=produced_;
  outcome_=State::Idle;
  return outcome;
 }
};
}
