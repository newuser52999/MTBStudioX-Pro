#pragma once
#include "media_playback_router.hpp"
#ifdef MTB_ENABLE_LIBVLC
#include <vlc/vlc.h>
#include <string>

namespace mtb::media {
// Optional general-media playback adapter. This is deliberately not an
// AudioBackend: low-latency game audio continues through the native mixer.
class LibVlcPlaybackProvider final:public PlaybackProvider {
 libvlc_instance_t* instance_=nullptr;
 libvlc_media_player_t* player_=nullptr;
 libvlc_media_t* media_=nullptr;
public:
 LibVlcPlaybackProvider()=default;
 LibVlcPlaybackProvider(const LibVlcPlaybackProvider&)=delete;
 LibVlcPlaybackProvider& operator=(const LibVlcPlaybackProvider&)=delete;
 ~LibVlcPlaybackProvider()override{close();}
 bool initialize(){
  if(instance_)return true;
  instance_=libvlc_new(0,nullptr);
  return instance_!=nullptr;
 }
 bool available()const override{return instance_!=nullptr;}
 bool play(const std::string& source,bool is_uri)override{
  if(source.empty()||!initialize())return false;
  stop();
  media_=is_uri?libvlc_media_new_location(instance_,source.c_str())
               :libvlc_media_new_path(instance_,source.c_str());
  if(!media_)return false;
  player_=libvlc_media_player_new(instance_);
  if(!player_){libvlc_media_release(media_);media_=nullptr;return false;}
  libvlc_media_player_set_media(player_,media_);
  if(libvlc_media_player_play(player_)!=0){stop();return false;}
  return true;
 }
 bool pause()override{if(!player_)return false;libvlc_media_player_set_pause(player_,1);return true;}
 bool resume()override{if(!player_)return false;libvlc_media_player_set_pause(player_,0);return true;}
 bool seek(std::int64_t position_ms)override{return player_&&position_ms>=0&&libvlc_media_player_set_time(player_,static_cast<libvlc_time_t>(position_ms))==0;}
 std::int64_t position_ms()const override{return player_?static_cast<std::int64_t>(libvlc_media_player_get_time(player_)):-1;}
 void stop()noexcept override{
  if(player_){libvlc_media_player_stop(player_);libvlc_media_player_release(player_);player_=nullptr;}
  if(media_){libvlc_media_release(media_);media_=nullptr;}
 }
 void close()noexcept{
  stop();
  if(instance_){libvlc_release(instance_);instance_=nullptr;}
 }
};
} // namespace mtb::media
#endif
