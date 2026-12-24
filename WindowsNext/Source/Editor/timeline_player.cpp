#include "timeline_player.hpp"
#include "../Core/audio_asset_importer.hpp"
#include <QFile>
#include <cmath>

namespace mtb::editor {

TimelinePlayer::TimelinePlayer(EditorDocument* doc,QObject* parent):QObject(parent),doc_(doc)
#ifdef _WIN32
 ,service_(&backend_)
#endif
{
 audio_=std::make_unique<app::TimelineAudio>(mixer_);
 timer_.setTimerType(Qt::PreciseTimer);
 timer_.setInterval(10);   // WASAPI keeps ~4 blocks (40 ms) queued; refill well before it drains
 connect(&timer_,&QTimer::timeout,this,[this]{pump();});
 // Any project edit or reload while playing invalidates the clips: stop cleanly.
 connect(doc_,&EditorDocument::opened,this,[this]{stop();audio_->reset();});
 connect(doc_,&EditorDocument::closed,this,[this]{stop();audio_->reset();});
}

TimelinePlayer::~TimelinePlayer(){
 timer_.stop();
 if(audio_)audio_->stop();
 service_.stop();
 audio_.reset();
}

bool TimelinePlayer::ensure_output(){
 if(output_running())return true;
 if(output_tried_)return false;
 output_tried_=true;
 if(!service_.available()){output_=tr("no audio output on this platform");return false;}
 const auto devices=service_.devices();
 const audio::AudioDevice* chosen=nullptr;
 for(const auto& d:devices)if(d.is_default){chosen=&d;break;}
 if(!chosen&&!devices.empty())chosen=&devices.front();
 if(!chosen){output_=tr("no audio output device");return false;}
 auto format=chosen->preferred;format.frames_per_buffer=480;
 if(!service_.configure(chosen->id,format)||!service_.start()){output_=tr("%1 could not be started").arg(QString::fromStdString(chosen->name));return false;}
 output_=QString::fromStdString(chosen->name);
 return true;
}

bool TimelinePlayer::load(std::uint64_t id,audio::DecodedWav& decoded)const{
 const auto* asset=doc_->session().assets().find(id);
 if(!asset||asset->kind!=sim_make::AssetKind::Audio||asset->state!=sim_make::AssetState::Imported)return false;
 QFile f(doc_->absolute_asset_path(*asset));
 if(!f.open(QIODevice::ReadOnly)||f.size()<12||f.size()>128ll*1024*1024)return false;
 const QByteArray data=f.readAll();
 std::vector<std::uint8_t> bytes(data.begin(),data.end());
 auto imported=audio::AudioAssetImporter::import_bytes(asset->relative_source,bytes);
 if(!imported||imported.asset.metadata.channels>2)return false;
 decoded=std::move(imported.asset.decoded);
 return true;
}

void TimelinePlayer::output_lost(){
 service_.stop();
 output_tried_=false; // retry enumeration on the next play
 output_=tr("audio device unavailable");
 Q_EMIT status(tr("Audio output stopped. Continuing silently until next play."));
}

void TimelinePlayer::flush_output(){
#ifdef _WIN32
 if(output_running()&&!backend_.flush_playback())output_lost();
#endif
}

bool TimelinePlayer::play(double from_s){
 if(!doc_->is_open())return false;
 auto& clock=doc_->session().media_playback();
 const auto from=std::uint64_t(std::llround(std::max(0.0,from_s)*1000));
 if(!clock.seek(from)||!clock.play()){Q_EMIT status(tr("Nothing to play from here."));return false;}
 flush_output();
 const bool sound=ensure_output();
 audio_ok_=true;
 Q_EMIT status(sound?tr("Playing through %1").arg(output_):tr("Playing silently: %1").arg(output_));
 last_ms_=last_progress_ms_=0;played_ms_=0;clock_.start();
 timer_.start();
 return true;
}

void TimelinePlayer::pause(){
 timer_.stop();
 flush_output();
 if(!doc_->is_open())return;
 doc_->session().media_playback().pause();
 audio_->update(doc_->session().media_timeline(),doc_->session().media_playback(),[this](std::uint64_t id,audio::DecodedWav& d){return load(id,d);});
 audio_->stop();
}

void TimelinePlayer::stop(){
 timer_.stop();
 flush_output();
 if(audio_)audio_->stop();
 if(doc_->is_open())doc_->session().media_playback().stop();
}

bool TimelinePlayer::playing()const{return doc_->is_open()&&doc_->session().media_playback().playing();}
double TimelinePlayer::position_s()const{return doc_->is_open()?doc_->session().media_playback().position_ms()/1000.0:0.0;}

bool TimelinePlayer::pump(){
 if(!doc_->is_open()){timer_.stop();return false;}
 auto& session=doc_->session();
 auto& clock=session.media_playback();
 const qint64 now=clock_.elapsed();
 auto elapsed=std::uint64_t(std::max<qint64>(0,now-last_ms_));
#ifdef _WIN32
 // Drive the playhead from consumed audio, including on UI stalls. The
 // monotonic timer remains the fallback if the endpoint stops responding.
 if(output_running()){
  std::uint64_t played=0;
  if(!backend_.playback_ms(played)||played<played_ms_||
     (played==played_ms_&&now-last_progress_ms_>500)){
   output_lost();
  }else{
   elapsed=played-played_ms_;
   if(elapsed)last_progress_ms_=now;
   played_ms_=played;
  }
 }
#endif
 clock.advance(elapsed);
 last_ms_=now;
 const bool ok=audio_->update(session.media_timeline(),clock,[this](std::uint64_t id,audio::DecodedWav& d){return load(id,d);});
 if(!ok&&audio_ok_){audio_ok_=false;Q_EMIT status(tr("Some timeline audio could not be played (unsupported or missing file)."));}
 if(output_running()&&clock.playing()&&!service_.render_available(mixer_))output_lost();
 Q_EMIT position_changed(clock.position_ms()/1000.0);
 if(!clock.playing()){timer_.stop();audio_->stop();Q_EMIT finished();}
 return ok;
}

float TimelinePlayer::offline_peak(int frames){
 if(output_running()||frames<=0)return 0;
 std::vector<float> buffer(std::size_t(frames)*2,0.0f);
 if(!mixer_.mix(buffer.data(),std::size_t(frames),48000,2))return 0;
 float peak=0;for(float v:buffer)peak=std::max(peak,std::abs(v));
 return peak;
}
}
