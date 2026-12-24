#pragma once
#include "video_process.hpp"
#include "../Core/dx12_viewport.hpp"
#include "../Core/windows_wasapi_backend.hpp"
#include <mutex>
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
 std::vector<unsigned char> latest;
 std::uint64_t serial=0;
 Clock::time_point epoch;
 std::atomic<bool> stop{false},cancel{false},queued{false};
 std::ofstream pcm;
 std::uint64_t samples=0;
 bool audio_error=false;
 Path temp,raw,packed;
 bool pump(Process& encoder,unsigned fps){
  struct Precision {
   MMRESULT result=timeBeginPeriod(1);
   ~Precision(){if(result==TIMERR_NOERROR)timeEndPeriod(1);}
  } precision;
  std::vector<unsigned char> pixels;
  std::uint64_t seen=0;
  for(;;){
   if(cancel)return false;
   auto deadline=epoch+std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(frame_ns(total,fps)));
   if(stop&&total&&deadline>=stop_time)return true;
   if(Clock::now()>deadline+std::chrono::seconds(3))return false;
   std::this_thread::sleep_until(deadline);
   {
    std::lock_guard<std::mutex> lock(guard);
    if(serial!=seen){pixels.swap(latest);seen=serial;}
    else ++repeated;
   }
   if(!stop&&!queued.exchange(true))PostMessageW(owner,tick,0,0);
   if(pixels.empty()||!encoder.send(pixels))return false;
   ++total;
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
   if(samples){
    Process join;
    if(!join.start(mux(temp.wstring(),raw.wstring(),packed.wstring()),log)||!join.finish(cancel))return false;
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
  queued=false;
  if(!view.copy_frame(latest))return false;
  ++serial;
  return true;
 }
 // Called on the application thread for each accepted WASAPI block.
 void audio(const float* data,size_t count,const audio::AudioFormat& f){
  if(!recording()||!f.sample_rate||!f.channels||audio_error)return;
  auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-epoch).count();
  auto begin=std::uint64_t(elapsed)*48000/1000000;
  auto length=(count*48000ull+f.sample_rate/2)/f.sample_rate;
  if(begin>samples){pcm.seekp(std::streamoff(begin*2*sizeof(float)));samples=begin;}
  for(;samples<begin+length;++samples){
   const float* src=data+((samples-begin)*f.sample_rate/48000)*f.channels;
   float pair[]={src[0],src[f.channels>1?1:0]};
   pcm.write(reinterpret_cast<const char*>(pair),sizeof(pair));
  }
  audio_error=!pcm;
 }
 void start(HWND window,const Settings& config,const Path& out){
  GUID id{};wchar_t suffix[40]{};
  if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,suffix,40))throw std::runtime_error("temporary name");
  owner=window;destination=out;
  auto base=out.wstring()+suffix;
  temp=base+L".video.mp4";raw=base+L".pcm";packed=base+L".mux.mp4";log=base+L".log";
  live=config.source==Source::Preview;
  total=repeated=samples=0;stop=false;cancel=false;queued=false;success=false;audio_error=false;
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
   stop_time=Clock::now();stop=true;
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
