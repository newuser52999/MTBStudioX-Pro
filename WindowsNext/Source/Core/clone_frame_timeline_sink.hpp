#pragma once
#include "clone_frame_sequence_store.hpp"
#include "media_timeline_video_sync.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <system_error>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
namespace mtb::clone {
// Rendering remains supplied by the studio viewport. This adapter maps the
// shared timeline's source position to an extracted frame and supplies bytes
// to that renderer, without owning UI or GPU resources.
class CloneFrameTimelineSink final : public sim_make::MediaVideoSink {
public:
 using FramePresenter=std::function<bool(std::uint64_t,const std::filesystem::path&,
                                         std::uint64_t,std::uint64_t,std::uint32_t)>;
 CloneFrameTimelineSink(std::filesystem::path working_data,FramePresenter presenter)
  : working_data_(std::move(working_data)),presenter_(std::move(presenter)){}
 bool register_sequence(std::uint64_t asset_id,std::string sequence_id,
                        std::uint32_t frames_per_second,std::uint64_t frame_count){
  if(!asset_id||sequence_id.empty()||sequence_id.size()>64U||frames_per_second==0U||
     frames_per_second>60U||frame_count==0U||frame_count>10000U)return false;
  for(char c:sequence_id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
     (c>='0'&&c<='9')||c=='_'||c=='-'))return false;
  sequences_[asset_id]=Sequence{std::move(sequence_id),frames_per_second,frame_count};
  return true;
 }
 bool supports_paused_preview()const override{return true;}
 bool open(const sim_make::MediaVideoCommand& command)override{
  const auto found=sequences_.find(command.asset_id);
  if(found==sequences_.end()||!std::filesystem::is_directory(
      working_data_/"Frames"/found->second.id))return false;
  active_[command.clip_id]=command.asset_id;return true;
 }
 bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)override{
  const auto active=active_.find(clip_id);if(active==active_.end())return false;
  return present_frame(clip_id,active->second,source_position_ms);
 }
 bool present(std::uint64_t clip_id,std::uint64_t source_position_ms)override{
  const auto active=active_.find(clip_id);if(active==active_.end())return false;
  return present_frame(clip_id,active->second,source_position_ms);
 }
 void close(std::uint64_t clip_id)noexcept override{active_.erase(clip_id);}
private:
 struct Sequence{std::string id;std::uint32_t fps;std::uint64_t count;};
 std::filesystem::path working_data_;
 FramePresenter presenter_;
 std::unordered_map<std::uint64_t,Sequence> sequences_;
 std::unordered_map<std::uint64_t,std::uint64_t> active_;
 bool present_frame(std::uint64_t clip_id,std::uint64_t asset_id,std::uint64_t source_ms){
  const auto found=sequences_.find(asset_id);
  if(found==sequences_.end()||!presenter_)return false;
  const auto& sequence=found->second;
  // Clamp before multiplication so arbitrary playhead positions cannot wrap.
  const auto sequence_duration_ms=
    (sequence.count*1000U+sequence.fps-1U)/sequence.fps;
  const auto index=source_ms>=sequence_duration_ms?sequence.count-1U:
    (source_ms*sequence.fps)/1000U;
  char name[32]{};std::snprintf(name,sizeof(name),"frame_%08llu.jpg",
    static_cast<unsigned long long>(index));
  const auto path=working_data_/"Frames"/sequence.id/name;
  std::error_code ec;
  if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
  const auto presentation_timestamp_ms=(index*1000U)/sequence.fps;
  return presenter_(clip_id,path,index,presentation_timestamp_ms,sequence.fps);
 }
};
} // namespace mtb::clone
