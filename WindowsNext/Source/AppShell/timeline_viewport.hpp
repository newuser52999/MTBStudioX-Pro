#pragma once
#include "../Core/media_timeline_image_sync.hpp"
#include "../Core/media_timeline_video_sync.hpp"
#include "../Core/rgba_image.hpp"
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace mtb::app {
// Supplies the pictures the viewport shows. The application decodes stills with
// WIC; a video decoder adapter supplies frames.
class TimelineMediaSource {
public:
 virtual ~TimelineMediaSource()=default;
 // Decodes a still image asset.
 virtual bool load_image(std::uint64_t asset_id,RgbaImage& image)=0;
 // Video. Without a decoder these keep their defaults and video clips report
 // failure, leaving stills and audio unaffected.
 virtual bool open_video(std::uint64_t /*asset_id*/){return false;}
 virtual bool seek_video(std::uint64_t /*asset_id*/,std::uint64_t /*source_position_ms*/){return false;}
 // Writes the frame covering source_position_ms and the time that frame starts
 // at, so presentation drift against the shared playhead can be measured.
 virtual bool video_frame(std::uint64_t /*asset_id*/,std::uint64_t /*source_position_ms*/,
                          RgbaImage& /*frame*/,std::uint64_t& /*frame_position_ms*/){return false;}
 // Exclusive end of the last returned frame. Zero means no known interval.
 virtual std::uint64_t video_frame_end_ms(std::uint64_t /*asset_id*/)const{return 0;}
 virtual void close_video(std::uint64_t /*asset_id*/)noexcept{}
};

// Shows timeline video and still clips in the viewport. One picture is shown at
// a time: a video clip takes the viewport over a still, and among clips of the
// same kind the lowest clip id wins, so the result does not depend on the order
// the sync layers call back in. The renderer reads frame() and redraws when
// revision() changes.
// Clips that share one asset share one decoder in the source. A hidden clip
// is parked instead of decoding in step when a lower clip id uses the same
// asset, so the decoder is not pulled between two source positions on every
// tick. A parked clip seeks once before it next decodes.
class TimelineViewport final:public sim_make::MediaVideoSink,public sim_make::MediaImageSink {
 TimelineMediaSource* source_=nullptr;
 RgbaImage video_frame_,image_frame_;
 std::unordered_map<std::uint64_t,std::uint64_t> video_assets_; // clip to asset
 std::unordered_set<std::uint64_t> parked_; // hidden clips sharing the shown decoder
 std::uint64_t video_clip_=0,image_clip_=0,revision_=0,frame_position_ms_=0;
 std::uint64_t frame_request_ms_=0,frame_end_ms_=0;
 std::int64_t drift_ms_=0;
 // True for a hidden clip when an open clip with a lower id uses the same
 // asset: that clip drives the shared decoder.
 bool parks(std::uint64_t clip_id,std::uint64_t asset_id)const{
  if(!video_clip_||video_clip_==clip_id)return false;
  for(const auto& item:video_assets_)if(item.first<clip_id&&item.second==asset_id)return true;
  return false;
 }
 static bool usable(const RgbaImage& image){return image.width&&image.height&&!image.pixels.empty();}
public:
 explicit TimelineViewport(TimelineMediaSource* source=nullptr):source_(source){}
 void set_source(TimelineMediaSource* source){clear();source_=source;}

 bool supports_paused_preview()const override{return true;}
 // Video clips.
 bool open(const sim_make::MediaVideoCommand& command)override{
  if(!source_||!command.clip_id||!command.asset_id||!source_->open_video(command.asset_id))return false;
  video_assets_[command.clip_id]=command.asset_id;
  return true;
 }
 bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)override{
  const auto found=video_assets_.find(clip_id);
  if(!source_||found==video_assets_.end())return false;
  if(clip_id==video_clip_)frame_end_ms_=0;
  // A lower clip drives the shared decoder; this one seeks when it resumes.
  if(parks(clip_id,found->second)){parked_.insert(clip_id);return true;}
  parked_.erase(clip_id);
  return source_->seek_video(found->second,source_position_ms);
 }
 bool present(std::uint64_t clip_id,std::uint64_t source_position_ms)override{
  const auto found=video_assets_.find(clip_id);
  if(!source_||found==video_assets_.end())return false;
  // A parked clip's decoder was left at another clip's position.
  const auto resume=[&]{
   return !parked_.erase(clip_id)||source_->seek_video(found->second,source_position_ms);
  };
  // Another video clip already owns the viewport; this one still decodes in step
  // unless a lower clip drives the same decoder.
  if(video_clip_&&video_clip_<clip_id){
   if(parks(clip_id,found->second)){parked_.insert(clip_id);return true;}
   if(!resume())return false;
   RgbaImage discarded;std::uint64_t ignored=0;
   return source_->video_frame(found->second,source_position_ms,discarded,ignored);
  }
  // Keep the uploaded texture until the playhead leaves this sample.
  // Snapshot its interval now since another clip can share the decoder.
  if(video_clip_!=clip_id||source_position_ms<frame_request_ms_||source_position_ms>=frame_end_ms_){
   if(!resume())return false;
   RgbaImage next;std::uint64_t frame_position_ms=0;
   if(!source_->video_frame(found->second,source_position_ms,next,frame_position_ms)||!usable(next))return false;
   video_frame_=std::move(next);video_clip_=clip_id;
   frame_position_ms_=frame_position_ms;
   frame_request_ms_=source_position_ms;
   frame_end_ms_=source_->video_frame_end_ms(found->second);
   ++revision_;
  }
  drift_ms_=static_cast<std::int64_t>(source_position_ms)-static_cast<std::int64_t>(frame_position_ms_);
  return true;
 }
 void close(std::uint64_t clip_id)noexcept override{
  const auto found=video_assets_.find(clip_id);
  if(found==video_assets_.end())return;
  if(source_)source_->close_video(found->second);
  video_assets_.erase(found);
  parked_.erase(clip_id);
  if(video_clip_!=clip_id)return;
  video_clip_=0;video_frame_={};frame_position_ms_=frame_request_ms_=frame_end_ms_=0;drift_ms_=0;++revision_; // a still may show again
 }

 // Still clips.
 bool show(const sim_make::MediaImageCommand& command)override{
  if(!source_||!command.clip_id||!command.asset_id)return false;
  if(image_clip_&&image_clip_<command.clip_id)return true;
  RgbaImage next;
  if(!source_->load_image(command.asset_id,next)||!usable(next))return false;
  image_frame_=std::move(next);image_clip_=command.clip_id;
  if(!video_clip_)++revision_;
  return true;
 }
 void hide(std::uint64_t clip_id)noexcept override{
  if(image_clip_!=clip_id)return;
  image_clip_=0;image_frame_={};
  if(!video_clip_)++revision_;
 }

 // Call when the project or its assets are replaced.
 void clear()noexcept{
  if(source_)for(const auto& item:video_assets_)source_->close_video(item.second);
  video_assets_.clear();parked_.clear();
  const bool was_showing=showing();
  video_clip_=image_clip_=0;video_frame_={};image_frame_={};
  frame_position_ms_=frame_request_ms_=frame_end_ms_=0;drift_ms_=0;
  if(was_showing)++revision_;
 }
 bool showing()const{return video_clip_||image_clip_;}
 bool showing_video()const{return video_clip_!=0;}
 const RgbaImage& frame()const{return video_clip_?video_frame_:image_frame_;}
 std::uint64_t revision()const{return revision_;}
 // Timeline time minus the shown frame's own time, for alignment checks.
 std::int64_t drift_ms()const{return drift_ms_;}
};
}
