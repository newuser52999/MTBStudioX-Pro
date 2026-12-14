#pragma once
#ifdef _WIN32
#include "windows_video_reader.hpp"
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace mtb::media {
// One viewport stream. Only immutable request data crosses to the decoder.
// Keep at most one queued request and one completed frame while the UI is busy.
class WindowsVideoPreview {
public:
 struct Result {
  std::uint64_t clip_id=0,source_ms=0;
  RgbaImage frame;
  bool ok=false;
 };
private:
 struct Request {
  std::filesystem::path file;
  std::uint64_t clip_id=0,source_ms=0,generation=0;
 };
 std::mutex mutex_;
 std::condition_variable changed_;
 bool closing_=false;
 std::optional<Request> pending_;
 std::optional<Result> ready_;
 std::filesystem::path file_;
 std::uint64_t generation_=0,clip_=0,revision_=0,last_ms_=0;
 std::thread worker_;

 void run(){
  const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  const bool started=SUCCEEDED(com)&&mtb::media::media_foundation_available()&&SUCCEEDED(MFStartup(MF_VERSION));
  std::unique_ptr<WindowsVideoReader> reader;
  std::uint64_t loaded=0,previous=0;
  for(;;){
   Request next;
   {
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait(lock,[this]{return closing_||pending_.has_value();});
    if(closing_)break;
    next=std::move(*pending_);
    pending_.reset();
   }
   if(!next.clip_id){reader.reset();continue;}
   Result decoded{next.clip_id,next.source_ms,{},false};
   try{
    if(started){
     if(!reader||loaded!=next.generation){
      reader=std::make_unique<WindowsVideoReader>();
      if(!reader->open(next.file)||(next.source_ms&&!reader->seek(next.source_ms)))reader.reset();
      loaded=next.generation;
     }else if(next.source_ms<previous||next.source_ms-previous>1000){
      if(!reader->seek(next.source_ms))reader.reset();
     }
     decoded.ok=reader&&reader->frame_at(next.source_ms,decoded.frame);
     previous=next.source_ms;
    }
   }catch(...){decoded.ok=false;}
   if(!decoded.ok)reader.reset();
   std::lock_guard<std::mutex> lock(mutex_);
   if(!closing_&&next.generation==generation_)ready_=std::move(decoded);
  }
  reader.reset();
  if(started)MFShutdown();
  if(SUCCEEDED(com))CoUninitialize();
 }
public:
 WindowsVideoPreview():worker_([this]{run();}){}
 WindowsVideoPreview(const WindowsVideoPreview&)=delete;
 WindowsVideoPreview& operator=(const WindowsVideoPreview&)=delete;
 ~WindowsVideoPreview(){
  {
   std::lock_guard<std::mutex> lock(mutex_);
   closing_=true;
  }
  changed_.notify_one();
  worker_.join();
 }
 // Supply the playhead's seek_revision even for forward seeks. A discontinuity
 // invalidates both queued output and any frame still being decoded.
 bool request(const std::filesystem::path& file,std::uint64_t clip_id,
              std::uint64_t source_ms,std::uint64_t seek_revision){
  if(!file.is_absolute()||!clip_id||source_ms>86400000){reset();return false;}
  {
   std::lock_guard<std::mutex> lock(mutex_);
   if(file!=file_||clip_id!=clip_||revision_!=seek_revision||source_ms<last_ms_){
    ++generation_;
    ready_.reset();
    file_=file;clip_=clip_id;revision_=seek_revision;
   }
   last_ms_=source_ms;
   pending_=Request{file,clip_id,source_ms,generation_};
  }
  changed_.notify_one();
  return true;
 }
 bool take(Result& result){
  std::lock_guard<std::mutex> lock(mutex_);
  if(!ready_)return false;
  result=std::move(*ready_);
  ready_.reset();
  return true;
 }
 void reset(){
  {
   std::lock_guard<std::mutex> lock(mutex_);
   ++generation_;clip_=0;file_.clear();
   pending_=Request{};
   ready_.reset();
  }
  changed_.notify_one();
 }
};
}
#endif
