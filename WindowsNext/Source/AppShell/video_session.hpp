#pragma once
#include "video_process.hpp"
#include "../Core/recording_audio.hpp"
#include "../Core/dx12_viewport.hpp"
#include "../Core/windows_wasapi_backend.hpp"
#include <mutex>
#include <condition_variable>
#include <fstream>
#include <chrono>
#include <mmsystem.h>

namespace mtb::video {
constexpr UINT tick=WM_APP+420,finished=WM_APP+421;
using Clock=std::chrono::steady_clock;

class Session {
 HWND owner=nullptr;
 std::thread worker;
 std::mutex guard;
 std::condition_variable changed;
 std::vector<unsigned char> latest;
 std::uint64_t serial=0;
 Clock::time_point epoch;
 std::atomic<bool> stop{false},cancel{false};
 std::ofstream pcm;
 RecordingAudio track;
 bool audio_error=false;
 Path temp,raw,packed;
 bool pump(Process& encoder,unsigned fps){
  struct Precision {
   MMRESULT result=timeBeginPeriod(1);
   ~Precision(){if(result==TIMERR_NOERROR)timeEndPeriod(1);}
  } precision;
  std::vector<unsigned char> pixels;
  std::unique_lock<std::mutex> lock(guard);
  pixels.swap(latest); // The menu captures frame zero before starting the worker.
  if(pixels.empty())return false;
  auto seen=serial;
  auto slot=[&](Clock::time_point t){
   return nearest_frame(std::chrono::duration_cast<std::chrono::nanoseconds>(t-epoch).count(),fps);
  };
  auto deadline=[&](std::uint64_t index){
   return epoch+std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(frame_ns(index,fps)));
  };
  auto emit_until=[&](std::uint64_t limit,bool fresh){
   while(total<limit){
    if(cancel||!encoder.send(pixels))return false;
    if(!fresh)++repeated;
    fresh=false;
    ++total;
   }
   return true;
  };
  auto previous_request=epoch;
  const auto period=deadline(1)-epoch;
  // At 120 FPS a half-frame is only 4.17 ms. Give a short stall one
  // whole interval to recover before duplicating a frame. Stop time
  // still rounds to the nearest slot so clip duration stays accurate.
  const auto grace=fps==120?period/2:Clock::duration::zero();
  for(;;){
   // At most one render is outstanding. Ask for it before writing the
   // previous image so GPU work can overlap a blocking FFmpeg pipe write.
   auto due=deadline(total+1);
   // If rendering itself consumed a whole interval, request the next
   // frame immediately. Rounding a late image to the nearest slot must
   // not impose extra idle time on a saturated renderer.
   if(Clock::now()-previous_request<period)
    changed.wait_until(lock,due,[&]{return stop.load();});
   if(stop){
    lock.unlock();
    return !cancel&&emit_until((std::max)(total+1,slot(stop_time)),true);
   }
   auto now=Clock::now();
   if(now>due+std::chrono::seconds(3))return false;
   previous_request=now;
   auto next=(std::max)(total+1,slot(now-grace));
   lock.unlock();
   PostMessageW(owner,tick,0,0);
   if(!emit_until(next,true))return false;
   lock.lock();
   // A late frame wakes us immediately instead of costing a second interval.
   // A modal dialog may delay dispatch for seconds. Keep the encoder
   // going with the previous image without queuing more window messages.
   while(!changed.wait_for(lock,std::chrono::milliseconds(250),[&]{return serial!=seen||stop.load();})){
    auto through=slot(Clock::now());
    if(through>total+3*fps)return false;
    lock.unlock();
    if(!emit_until(through,false))return false;
    lock.lock();
   }
   if(serial==seen){
    lock.unlock();
    return !cancel&&emit_until(slot(stop_time),false);
   }
   pixels.swap(latest);
   seen=serial;
  }
 }
 Clock::time_point stop_time;
 bool run(const Settings& config){
  Process encoder;
  if(!encoder.start(encode(config,temp.wstring()),log))return false;
  if(live&&!pump(encoder,config.fps))return false;
  if(!encoder.finish(cancel)||cancel)return false;
  Path result=temp;
  if(live){
   if(!stop||audio_error)return false;
   if(track.frames()){
    Process join;
    if(!join.start(mux(temp.wstring(),raw.wstring(),packed.wstring(),total,config.fps),log)||!join.finish(cancel))return false;
    result=packed;
   }
  }
  // The user chose a new path. Never replace a file created while encoding.
  return !cancel&&MoveFileExW(result.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH);
 }
public:
 bool live=false,success=false;
 std::uint64_t total=0,repeated=0;
 Path log,destination;
 bool active()const{return worker.joinable();}
 bool recording()const{return active()&&live&&!stop;}
 bool frame(Dx12Viewport& view){
  std::lock_guard<std::mutex> lock(guard);
  if(!view.copy_frame(latest))return false;
  ++serial;
  changed.notify_one();
  return true;
 }
 // Called on the application thread for each accepted WASAPI block.
 void audio(const float* data,size_t count,const audio::AudioFormat& f,std::uint64_t generation=0){
  if(!recording()||!f.sample_rate||!f.channels||audio_error)return;
  auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-epoch).count();
  audio_error=!track.append(pcm,data,count,f.sample_rate,f.channels,elapsed,generation);
 }
 void start(HWND window,const Settings& config,const Path& out){
  GUID id{};wchar_t suffix[40]{};
  if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,suffix,40))throw std::runtime_error("temporary name");
  owner=window;destination=out;
  auto base=out.wstring()+suffix;
  temp=base+L".video.mp4";raw=base+L".pcm";packed=base+L".mux.mp4";log=base+L".log";
  live=config.source==Source::Preview;
  track.reset();total=repeated=0;stop=false;cancel=false;success=false;audio_error=false;
  if(live){
   pcm.open(raw,std::ios::binary);
   if(!pcm)throw std::runtime_error("temporary audio");
  }
  epoch=Clock::now();
  worker=std::thread([this,config]{
   try{success=run(config);}catch(...){success=false;}
   PostMessageW(owner,finished,0,0);
  });
 }
 void end(bool abort=false){
  if(abort)cancel=true;
  if(!stop){
   if(pcm.is_open()){pcm.close();if(!pcm)audio_error=true;}
   std::lock_guard<std::mutex> lock(guard);
   stop_time=Clock::now();stop=true;
   changed.notify_one();
  }
 }
 void collect(){
  if(active())worker.join();
  if(pcm.is_open())pcm.close();
  DeleteFileW(raw.c_str());DeleteFileW(temp.c_str());DeleteFileW(packed.c_str());
  if(success||cancel)DeleteFileW(log.c_str());
  latest.clear();serial=0;
 }
 bool cancelled()const{return cancel;}
 ~Session(){if(active()){end(true);collect();}}
};
}
