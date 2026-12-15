#pragma once
#include "project_wav_name.hpp"
#include <algorithm>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <cstdint>
#include <string>
#include <vector>
#include <utility>

namespace mtb::sim_make {
enum class MediaClipKind : std::uint8_t { Video, Audio, Image, Subtitle };
struct MediaTimelineClip {
 std::uint64_t id=0,track_id=0,asset_id=0;
 MediaClipKind kind=MediaClipKind::Video;
 std::uint64_t start_ms=0,source_in_ms=0,duration_ms=0;
 std::string text;
 std::uint64_t end_ms()const{return start_ms+duration_ms;}
};
// Runtime snapshot only. A deleted asset ID can be reused by another import.
struct TimelineAudioSource {
 std::string relative_source,content_hash;
 bool wav=false;
};
// Sharing one immutable snapshot per live asset lets previews detect even a
// hashless reimport at the same path, without comparing strings every tick.
using TimelineAudioSourcePtr=std::shared_ptr<const TimelineAudioSource>;
class MediaTimeline {
 static constexpr std::uint64_t max_duration_ms=24ull*60ull*60ull*1000ull;
 std::vector<MediaTimelineClip> clips_;
 // Runtime locations only. The project format continues to store relative
 // asset names, and no pointer into an asset catalog survives a session move.
 mutable std::filesystem::path audio_root_;
 std::unordered_map<std::uint64_t,TimelineAudioSourcePtr> audio_sources_;
 static bool earlier(const MediaTimelineClip& a,const MediaTimelineClip& b){
  if(a.start_ms!=b.start_ms)return a.start_ms<b.start_ms;
  if(a.track_id!=b.track_id)return a.track_id<b.track_id;
  return a.id<b.id;
 }
 // Saved projects already arrive in playback order. Insert only the new
 // element instead of sorting all previously loaded clips again.
 void insert_ordered(MediaTimelineClip clip){
  if(clips_.empty()||earlier(clips_.back(),clip)){
   clips_.push_back(std::move(clip));
   return;
  }
  auto slot=std::lower_bound(clips_.begin(),clips_.end(),clip,earlier);
  clips_.insert(slot,std::move(clip));
 }
 void replace(std::vector<MediaTimelineClip>::iterator it,MediaTimelineClip clip){
  if(it->start_ms==clip.start_ms){*it=std::move(clip);return;}
  clips_.erase(it);
  insert_ordered(std::move(clip));
 }
 bool valid(const MediaTimelineClip& c,const AssetCatalog& assets)const{
  if(!c.id||!c.track_id||!c.duration_ms||c.duration_ms>max_duration_ms||
     c.start_ms>max_duration_ms-c.duration_ms||c.source_in_ms>max_duration_ms-c.duration_ms||
     static_cast<unsigned>(c.kind)>static_cast<unsigned>(MediaClipKind::Subtitle)||
     c.text.size()>4096)return false;
  if(c.kind==MediaClipKind::Subtitle)return c.asset_id==0&&!c.text.empty();
  const auto* asset=assets.find(c.asset_id);
  if(!asset||asset->state!=AssetState::Imported)return false;
  if(c.kind==MediaClipKind::Audio&&asset->kind!=AssetKind::Audio)return false;\n  if(c.kind==MediaClipKind::Video&&asset->kind!=AssetKind::Video)return false;\n  if(c.kind==MediaClipKind::Image&&asset->kind!=AssetKind::Image&&asset->kind!=AssetKind::FrameSequence)return false;\n  return c.text.empty();
 }
public:
 void bind_audio_root(const std::filesystem::path& root)const{audio_root_=root;}
 const std::filesystem::path& audio_root()const{return audio_root_;}
 TimelineAudioSourcePtr audio_source(std::uint64_t id)const{
  const auto found=audio_sources_.find(id);
  return found==audio_sources_.end()?nullptr:found->second;
 }
 std::filesystem::path wav_path(std::uint64_t id)const{
  const auto source=audio_source(id);
  if(audio_root_.empty()||!source||!source->wav)return {};
  return audio_root_/std::filesystem::u8path(source->relative_source);
 }
 const std::vector<MediaTimelineClip>& clips()const{return clips_;}
 std::size_t size()const{return clips_.size();}
 const MediaTimelineClip* find(std::uint64_t id)const{
  for(const auto& c:clips_)if(c.id==id)return &c;return nullptr;
 }
 bool add(const MediaTimelineClip& clip,const AssetCatalog& assets){
  if(clips_.size()>=10000||!valid(clip,assets)||find(clip.id))return false;
  if(clip.kind==MediaClipKind::Audio){
   const auto& asset=*assets.find(clip.asset_id);
   auto& source=audio_sources_[clip.asset_id];
   if(!source||source->relative_source!=asset.relative_source||source->content_hash!=asset.content_hash)
    source=std::make_shared<const TimelineAudioSource>(TimelineAudioSource{
     asset.relative_source,asset.content_hash,audio::project_wav(asset)});
  }
  insert_ordered(clip);
  return true;
 }
 bool move(std::uint64_t id,std::uint64_t new_start_ms,const AssetCatalog& assets){
  auto it=std::find_if(clips_.begin(),clips_.end(),[id](const auto& c){return c.id==id;});
  if(it==clips_.end())return false;
  auto candidate=*it;candidate.start_ms=new_start_ms;
  if(!valid(candidate,assets))return false;
  replace(it,std::move(candidate));
  return true;
 }
 bool trim(std::uint64_t id,std::uint64_t new_start_ms,std::uint64_t new_source_in_ms,
           std::uint64_t new_duration_ms,const AssetCatalog& assets){
  auto it=std::find_if(clips_.begin(),clips_.end(),[id](const auto& c){return c.id==id;});
  if(it==clips_.end())return false;
  auto candidate=*it;candidate.start_ms=new_start_ms;
  candidate.source_in_ms=new_source_in_ms;candidate.duration_ms=new_duration_ms;
  if(!valid(candidate,assets))return false;
  replace(it,std::move(candidate));
  return true;
 }
 bool split(std::uint64_t id,std::uint64_t split_at_ms,std::uint64_t right_clip_id,
            const AssetCatalog& assets){
  auto it=std::find_if(clips_.begin(),clips_.end(),[id](const auto& c){return c.id==id;});
  if(it==clips_.end()||clips_.size()>=10000||!right_clip_id||find(right_clip_id))return false;
  const auto offset=split_at_ms>it->start_ms?split_at_ms-it->start_ms:0;
  if(offset==0||offset>=it->duration_ms)return false;
  auto left=*it;auto right=*it;
  left.duration_ms=offset;
  right.id=right_clip_id;right.start_ms=split_at_ms;
  right.source_in_ms+=offset;right.duration_ms-=offset;
  if(!valid(left,assets)||!valid(right,assets))return false;
  // The right half always sorts after the original. Commit the shorter
  // duration only after insertion succeeds, using an index across reallocation.
  const auto index=static_cast<std::size_t>(it-clips_.begin());
  insert_ordered(std::move(right));
  clips_[index].duration_ms=offset;
  return true;
 }
 bool remove(std::uint64_t id){
  auto it=std::find_if(clips_.begin(),clips_.end(),[id](const auto& c){return c.id==id;});
  if(it==clips_.end())return false;
  const auto audio_id=it->kind==MediaClipKind::Audio?it->asset_id:0;
  clips_.erase(it);
  if(audio_id&&std::none_of(clips_.begin(),clips_.end(),[audio_id](const auto& clip){
   return clip.kind==MediaClipKind::Audio&&clip.asset_id==audio_id;
  }))audio_sources_.erase(audio_id);
  return true;
 }
 bool replace_all(const std::vector<MediaTimelineClip>& replacement,const AssetCatalog& assets){
  if(replacement.size()>10000U)return false;
  MediaTimeline candidate;candidate.audio_root_=audio_root_;
  for(const auto& clip:replacement)if(!candidate.add(clip,assets))return false;
  clips_.swap(candidate.clips_);audio_sources_.swap(candidate.audio_sources_);return true;
 }
 void clear(){clips_.clear();audio_sources_.clear();}
};
} // namespace mtb::sim_make
