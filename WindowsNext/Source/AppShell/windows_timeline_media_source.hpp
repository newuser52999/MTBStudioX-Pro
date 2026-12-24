#pragma once
#ifdef _WIN32
#include "timeline_viewport.hpp"
#include "../Core/windows_video_reader.hpp"
#include <memory>

namespace mtb::app {
// Base for the Windows WIC image source. Resolve only validated project files.
// All synchronous calls run on the same COM-initialized thread.
class WindowsTimelineMediaSource:public TimelineMediaSource {
 struct Stream {
  media::WindowsVideoReader reader;
  unsigned users=1;
  std::uint64_t previous=0;
 };
 std::unordered_map<std::uint64_t,std::unique_ptr<Stream>> streams_;
 bool started_=false;

 void shutdown_if_idle()noexcept{
  if(started_&&streams_.empty()){
   MFShutdown();
   started_=false;
  }
 }
protected:
 virtual std::filesystem::path video_path(std::uint64_t asset_id)const=0;
public:
 ~WindowsTimelineMediaSource()override{
  streams_.clear();
  shutdown_if_idle();
 }
 bool open_video(std::uint64_t id)override{
  if(!id)return false;
  auto found=streams_.find(id);
  if(found!=streams_.end()){
   ++found->second->users;
   return true;
  }
  const auto file=video_path(id);
  if(!file.is_absolute())return false;
  if(!started_){
   if(!mtb::media::media_foundation_available()||FAILED(MFStartup(MF_VERSION)))return false;
   started_=true;
  }
  auto stream=std::make_unique<Stream>();
  if(!stream->reader.open(file)){
   stream.reset();
   shutdown_if_idle();
   return false;
  }
  streams_.emplace(id,std::move(stream));
  return true;
 }
 bool seek_video(std::uint64_t id,std::uint64_t ms)override{
  const auto found=streams_.find(id);
  if(found==streams_.end()||!found->second->reader.seek(ms))return false;
  found->second->previous=ms;
  return true;
 }
 bool video_frame(std::uint64_t id,std::uint64_t ms,RgbaImage& frame,std::uint64_t& frame_ms)override{
  const auto found=streams_.find(id);
  if(found==streams_.end())return false;
  auto& stream=*found->second;
  // Two clips can reference the same file at different source positions.
  if((ms<stream.previous||ms-stream.previous>1000)&&!stream.reader.seek(ms))return false;
  if(!stream.reader.frame_at(ms,frame))return false;
  frame_ms=stream.reader.frame_position_ms();
  stream.previous=ms;
  return true;
 }
 std::uint64_t video_frame_end_ms(std::uint64_t id)const override{
  const auto found=streams_.find(id);
  return found==streams_.end()?0:found->second->reader.frame_end_ms();
 }
 void close_video(std::uint64_t id)noexcept override{
  const auto found=streams_.find(id);
  if(found==streams_.end())return;
  if(--found->second->users==0)streams_.erase(found);
  shutdown_if_idle();
 }
};
}
#endif
