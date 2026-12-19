#pragma once
#ifdef _WIN32
#include "media_timeline_video_sync.hpp"
#include "windows_video_reader.hpp"
#include "project_video_asset_resolver.hpp"
#include <functional>
#include <memory>

namespace mtb::media {
// The caller resolves catalog IDs to validated local files. A null frame
// removes the named clip from the viewport. Callbacks must not throw.
class WindowsTimelineVideoSink final:public sim_make::MediaVideoSink {
 using Resolve=std::function<std::filesystem::path(std::uint64_t)>;
 using Present=std::function<bool(std::uint64_t,const RgbaImage*)>;
 Resolve resolve_;
 Present present_;
 std::unordered_map<std::uint64_t,std::unique_ptr<WindowsVideoReader>> readers_;
public:
 WindowsTimelineVideoSink(Resolve resolve,Present present)
  :resolve_(std::move(resolve)),present_(std::move(present)){}
 WindowsTimelineVideoSink(ProjectVideoAssetResolver resolver,Present present)
  :resolve_([resolver=std::move(resolver)](std::uint64_t id){return resolver.resolve(id);}),
   present_(std::move(present)){}
 bool supports_paused_preview()const override{return true;}
 bool open(const sim_make::MediaVideoCommand& command)override{
  if(!resolve_||!present_||!command.clip_id||!command.asset_id||readers_.count(command.clip_id))return false;
  auto reader=std::make_unique<WindowsVideoReader>();
  if(!reader->open(resolve_(command.asset_id))||
     (command.source_position_ms&&!reader->seek(command.source_position_ms)))return false;
  readers_.emplace(command.clip_id,std::move(reader));
  return true;
 }
 bool seek(std::uint64_t id,std::uint64_t ms)override{
  auto it=readers_.find(id);
  return it!=readers_.end()&&it->second->seek(ms);
 }
 bool present(std::uint64_t id,std::uint64_t ms)override{
  auto it=readers_.find(id);
  RgbaImage frame;
  return it!=readers_.end()&&it->second->frame_at(ms,frame)&&present_(id,&frame);
 }
 void close(std::uint64_t id)noexcept override{
  if(readers_.erase(id))present_(id,nullptr);
 }
};
}
#endif
