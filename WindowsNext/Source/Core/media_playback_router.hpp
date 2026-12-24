#pragma once
#include <cstdint>
#include <string>

namespace mtb::media {
enum class ProviderKind { Native, LibVlc };
class PlaybackProvider {
public:
 virtual ~PlaybackProvider()=default;
 virtual bool available()const=0;
 virtual bool play(const std::string& source,bool is_uri)=0;
 virtual void stop()noexcept=0;
 virtual bool pause(){return false;}
 virtual bool resume(){return false;}
 virtual bool seek(std::int64_t){return false;}
 virtual std::int64_t position_ms()const{return -1;}
};
struct PlaybackResult {
 ProviderKind provider=ProviderKind::Native;
 bool played=false;
 bool used_fallback=false;
};
class PlaybackRouter {
 PlaybackProvider* native_=nullptr;
 PlaybackProvider* libvlc_=nullptr;
 ProviderKind selected_=ProviderKind::Native;
 bool fallback_enabled_=true;
 PlaybackProvider* active_=nullptr;
 PlaybackProvider* provider(ProviderKind kind)const{
  return kind==ProviderKind::LibVlc?libvlc_:native_;
 }
 // A provider may open a stream before returning false or throwing.
 // Preserve the original exception and release any partial start.
 static bool try_start(PlaybackProvider& output,const std::string& source,bool is_uri){
  struct StartGuard {
   PlaybackProvider& provider;
   bool started=false;
   ~StartGuard()noexcept{if(!started)provider.stop();}
  } guard{output};
  guard.started=output.play(source,is_uri);
  return guard.started;
 }
public:
 void set_native_provider(PlaybackProvider* value){if(native_!=value&&(selected_==ProviderKind::Native||(active_&&active_==native_)))stop();native_=value;}
 void set_libvlc_provider(PlaybackProvider* value){if(libvlc_!=value&&(selected_==ProviderKind::LibVlc||(active_&&active_==libvlc_)))stop();libvlc_=value;}
 bool select(ProviderKind kind){
  auto* candidate=provider(kind);
  if(!candidate||!candidate->available())return false;
  stop();selected_=kind;return true;
 }
 ProviderKind selected()const{return selected_;}
 bool fallback_enabled()const{return fallback_enabled_;}
 void set_fallback_enabled(bool enabled){fallback_enabled_=enabled;}
 bool available()const{auto* p=provider(selected_);return p&&p->available();}
 PlaybackResult play(const std::string& source,bool is_uri=false){
  PlaybackResult result;result.provider=selected_;
  if(source.empty())return result;
  auto* selected=provider(selected_);
  const bool selected_available=selected&&selected->available();
  // An unavailable provider can still own an open stream. Stop it before
  // dropping the active pointer, including when falling back to Native.
  if(active_&&(active_!=selected||!selected_available))active_->stop();
  active_=nullptr;
  if(selected_available){
   if(try_start(*selected,source,is_uri)){active_=selected;result.played=true;return result;}
  }
  if(selected_!=ProviderKind::Native&&fallback_enabled_&&native_&&native_->available()){
   if(try_start(*native_,source,is_uri)){
    active_=native_;result.provider=ProviderKind::Native;result.played=true;result.used_fallback=true;
   }
  }
  return result;
 }
 bool pause(){auto* p=active_;return p&&p->available()&&p->pause();}
 bool resume(){auto* p=active_;return p&&p->available()&&p->resume();}
 bool seek(std::int64_t position_ms){auto* p=active_;return position_ms>=0&&p&&p->available()&&p->seek(position_ms);}
 std::int64_t position_ms()const{auto* p=active_;return p&&p->available()?p->position_ms():-1;}
 void stop()noexcept{
  active_=nullptr;
  if(native_)native_->stop();
  if(libvlc_)libvlc_->stop();
 }
};
} // namespace mtb::media
