#include "../Source/Core/media_playback_router.hpp"
#include <string>
using namespace mtb::media;
class FakeProvider final:public PlaybackProvider{
public:
 bool ready=true,accept=true,paused=false;std::int64_t position=0;unsigned plays=0,stops=0,seeks=0;std::string last;
 bool available()const override{return ready;}
 bool play(const std::string& source,bool)override{++plays;last=source;return accept;}
 void stop()noexcept override{++stops;paused=false;}
 bool pause()override{paused=true;return true;}
 bool resume()override{paused=false;return true;}
 bool seek(std::int64_t value)override{if(value<0)return false;position=value;++seeks;return true;}
 std::int64_t position_ms()const override{return position;}
};
int main(){
 PlaybackRouter router;FakeProvider native,vlc;
 if(router.available())return 1;
 router.set_native_provider(&native);router.set_libvlc_provider(&vlc);
 if(!router.available()||router.selected()!=ProviderKind::Native)return 2;
 auto r=router.play("music.wav");
 if(!r.played||r.provider!=ProviderKind::Native||native.plays!=1)return 3;
 if(!router.select(ProviderKind::LibVlc)||router.selected()!=ProviderKind::LibVlc)return 4;
 r=router.play("https://media.example.test/video.mp4",true);
 if(!r.played||r.provider!=ProviderKind::LibVlc||r.used_fallback||vlc.plays!=1)return 5;
 if(!router.pause()||!vlc.paused||!router.resume()||vlc.paused)return 13;
 if(!router.seek(1234)||vlc.seeks!=1||router.position_ms()!=1234||router.seek(-1))return 14;
 vlc.accept=false;
 const auto stops_before_fallback=vlc.stops;
 r=router.play("music.wav");
 if(!r.played||!r.used_fallback||r.provider!=ProviderKind::Native||native.plays!=2||vlc.stops!=stops_before_fallback+1)return 6;
 if(!router.pause()||!native.paused||vlc.paused||!router.resume()||native.paused)return 15;
 if(!router.seek(2345)||router.position_ms()!=2345||native.seeks!=1||vlc.seeks!=1)return 16;
 router.set_fallback_enabled(false);
 r=router.play("broken.wav");
 if(r.played||r.used_fallback||native.plays!=2)return 7;
 vlc.accept=true;vlc.ready=false;
 if(router.select(ProviderKind::LibVlc))return 8;
 if(router.selected()!=ProviderKind::LibVlc)return 9;
 router.set_fallback_enabled(true);
 r=router.play("fallback.wav");
 if(!r.played||!r.used_fallback||r.provider!=ProviderKind::Native)return 10;
 router.stop();
 if(router.pause()||router.resume()||router.seek(0)||router.position_ms()!=-1)return 17;
 if(native.stops==0||vlc.stops==0)return 11;
 r=router.play("");
 if(r.played)return 12;
 // Availability can disappear while a provider still owns a stream.
 vlc.ready=true;
 if(!router.play("first.mp4").played||!router.pause())return 18;
 vlc.ready=false;
 const auto unavailable_vlc_stops=vlc.stops;
 r=router.play("second.wav");
 if(!r.played||!r.used_fallback||vlc.stops!=unavailable_vlc_stops+1||vlc.paused)return 19;
 if(!router.select(ProviderKind::Native)||!router.play("first.wav").played||!router.pause())return 20;
 native.ready=false;
 const auto unavailable_native_stops=native.stops;
 r=router.play("second.wav");
 if(r.played||native.stops!=unavailable_native_stops+1||native.paused||router.position_ms()!=-1)return 21;
 // With fallback disabled, the unavailable active provider still stops.
 vlc.ready=true;
 if(!router.select(ProviderKind::LibVlc)||!router.play("first.mp4").played||!router.pause())return 22;
 router.set_fallback_enabled(false);
 vlc.ready=false;
 const auto disabled_stops=vlc.stops;
 r=router.play("second.mp4");
 if(r.played||r.used_fallback||vlc.stops!=disabled_stops+1||vlc.paused)return 23;
 return 0;
}
