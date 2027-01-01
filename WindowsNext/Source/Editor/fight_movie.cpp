#include "fight_movie.hpp"
#include "cinema_renderer.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QTemporaryDir>
#include <cmath>
#include <numbers>

namespace mtb::editor {
namespace {
struct Plan { std::vector<std::size_t> step; std::vector<bool> slow; std::vector<double> hit_times; };
// Sim steps are 10 ms. Frame k of the full-speed shot shows step
// floor(k * den * 100 / num); the slow shot spreads the last slow_seconds
// before the final K.O. over 1/slow as long.
Plan plan(const fighting::Replay& r,const FightMovieSettings& s,std::size_t& koStep,std::vector<std::size_t>& hits){
 // Steps per second from the replay's own dt (review: not always 100).
 const std::uint64_t sps=std::max<std::uint64_t>(1,std::uint64_t(std::llround(1.0/r.config.dt)));
 const double dt=1.0/double(sps);
 fighting::BoutState b;fighting::start_bout(b,r.config,r.rules);
 koStep=0;hits.clear();
 std::size_t lastRoundStart=0,lastRoundHit=0;bool endedByKo=false;
 for(std::size_t i=0;i<r.steps.size();++i){
  const auto before=b.phase;const auto round=b.round;
  fighting::step_bout(b,r.steps[i].pads,r.config);
  if(b.round!=round){lastRoundStart=i+1;lastRoundHit=0;}
  if(before==fighting::BoutPhase::Fighting)
   for(unsigned t=1;t<=2;++t)if(b.match.stage.match().last_hit(t).landed){hits.push_back(i+1);lastRoundHit=i+1;}
  if(before==fighting::BoutPhase::Fighting&&b.phase==fighting::BoutPhase::RoundOver){koStep=i+1;endedByKo=b.round_end==fighting::RoundEnd::KnockOut;}
 }
 // Slow motion shows how the bout ended: the last round's K.O., or its last
 // hit when it went to time; nothing when the last round had no hit at all.
 std::size_t focus=endedByKo&&koStep>=lastRoundStart?koStep:lastRoundHit;
 Plan p;
 const std::size_t total=r.steps.size();
 const auto full=std::size_t((std::uint64_t(total)*std::uint64_t(s.num)+std::uint64_t(s.den)*sps-1)/(std::uint64_t(s.den)*sps));
 for(std::size_t k=0;k<full;++k){p.step.push_back(std::min<std::size_t>(total,std::size_t(std::uint64_t(k)*s.den*sps/s.num)));p.slow.push_back(false);}
 std::size_t start=0,end=0;
 if(focus){
  const std::size_t span=std::size_t(s.slow_seconds*double(sps));
  start=std::max(focus>span?focus-span:0,lastRoundStart); // never reach into the previous round
  // Half a second past the finishing moment (at slow speed) so it is seen
  // and heard: a beep at the very last instant would be cut off.
  end=std::min(total,focus+std::size_t(0.5*double(sps)*s.slow));
  const double slowDuration=double(end-start)*dt/s.slow;
  const auto slowFrames=std::size_t(std::ceil(slowDuration*s.num/s.den));
  for(std::size_t j=0;j<slowFrames;++j){
   const double t=double(j)*s.den/s.num*s.slow; // seconds of sim after start
   p.step.push_back(std::min(end,start+std::size_t(std::floor(t*double(sps)+1e-9))));p.slow.push_back(true);
  }
 }
 koStep=focus;
 const double fullDuration=double(full)*s.den/s.num;
 for(auto h:hits){
  p.hit_times.push_back(double(h)*dt);
  if(focus&&h>=start&&h<=end)p.hit_times.push_back(fullDuration+double(h-start)*dt/s.slow);
 }
 return p;
}

bool write_wav(const QString& path,double seconds,const std::vector<double>& hits){
 const int rate=48000;const auto n=std::size_t(std::ceil(seconds*rate));
 std::vector<qint16> pcm(n,0);
 for(double t:hits){
  const auto at=std::size_t(std::llround(t*rate));
  for(std::size_t i=0;i<std::size_t(rate*0.03)&&at+i<n;++i)pcm[at+i]=qint16(20000*std::sin(2*std::numbers::pi*1000*double(i)/rate));
 }
 QFile f(path);if(!f.open(QIODevice::WriteOnly))return false;
 auto u32=[&](quint32 v){f.write(reinterpret_cast<const char*>(&v),4);};auto u16=[&](quint16 v){f.write(reinterpret_cast<const char*>(&v),2);};
 const quint32 bytes=quint32(n*2);
 f.write("RIFF");u32(36+bytes);f.write("WAVEfmt ");u32(16);u16(1);u16(1);u32(rate);u32(rate*2);u16(2);u16(16);f.write("data");u32(bytes);
 f.write(reinterpret_cast<const char*>(pcm.data()),qint64(bytes));
 return f.error()==QFile::NoError;
}

double psnr(const uchar* a,const uchar* b,qsizetype n){
 double se=0;for(qsizetype i=0;i<n;++i){const double d=double(a[i])-b[i];se+=d*d;}
 if(se==0)return 99;
 return 10*std::log10(255.0*255.0/(se/double(n)));
}
}

QString FightMovieReport::summary()const{
 return QStringLiteral("%1 frames (%2 full speed + %3 slow) %4 s, %5; every frame decoded %6 (min PSNR %7 dB), timestamps exact %8, %9 hit sounds, audio in sync %10 (max offset %11 ms); export %12 ms, verify %13 ms")
  .arg(frames).arg(full_frames).arg(slow_frames).arg(duration,0,'f',3).arg(codec).arg(every_frame_decoded?"yes":"NO").arg(min_psnr,0,'f',1)
  .arg(timestamps_exact?"yes":"NO").arg(hits).arg(audio_in_sync?"yes":"NO").arg(max_audio_offset_ms,0,'f',1).arg(export_ms,0,'f',0).arg(verify_ms,0,'f',0);
}

QString export_fight_movie(FightView& view,const fighting::Replay& replay,const QString& output,
                           const FightMovieSettings& s,FightMovieReport& rep){
 rep={};
 if(s.num<=0||s.den<=0||!(s.slow>=0.05&&s.slow<=1)||!(s.slow_seconds>0&&s.slow_seconds<=60)||s.size.width()%2||s.size.height()%2)return QObject::tr("Invalid movie settings.");
 {
  // Only a replay that replays exactly is filmed (review: it could render a
  // different fight and still report "verified").
  fighting::BoutState check;
  const long v=fighting::verify_bout(replay,check);
  if(v!=-1)return v==-2?QObject::tr("The replay's rules are not valid."):QObject::tr("The replay no longer matches this version of the game (step %1); it can't be filmed.").arg(v);
  for(const auto& id:replay.fighter){bool found=false;for(const auto& f:view.roster())found|=f.id.toStdString()==id;
   if(!found)return QObject::tr("The replay's fighter \"%1\" is not in this project.").arg(QString::fromStdString(id));}
  // Review fix: a replay's arena must exist (a "stage" replay needs the
  // project's layers), not silently fall back to another arena.
  if(!replay.arena.empty()){bool found=false;for(const auto& a:view.arenas())found|=a.id.toStdString()==replay.arena;
   if(!found)return replay.arena=="stage"?QObject::tr("The replay was fought on the Stage Studio arena, but this project has no stage layers that load."):QObject::tr("The replay's arena \"%1\" is not available.").arg(QString::fromStdString(replay.arena));}
 }
 std::size_t ko=0;std::vector<std::size_t> hits;
 const auto p=plan(replay,s,ko,hits);
 if(p.step.empty())return QObject::tr("The replay is empty.");
 view.resize(s.size);
 // Renders frame k: replays up to its step (restarting when time goes back).
 std::size_t current=0;
 auto render=[&](int k)->QImage{
  const auto want=p.step[std::size_t(k)];
  if(k==0||want<current){if(!view.load_replay(replay))return {};current=0;}
  while(current<want&&view.playback_step())++current;
  view.set_caption(p.slow[std::size_t(k)]?QObject::tr("REPLAY x%1").arg(s.slow):QString());
  QImage img(s.size,QImage::Format_RGB888);img.fill(Qt::black);
  {QPainter painter(&img);view.render(&painter);}
  return img;
 };
 rep.frames=int(p.step.size());
 for(bool sl:p.slow)(sl?rep.slow_frames:rep.full_frames)++;
 rep.duration=double(rep.frames)*s.den/s.num;
 struct Caption{FightView& v;~Caption(){v.set_caption({});}} clearCaption{view}; // also on errors
 rep.hits=int(p.hit_times.size());
 QTemporaryDir work(QFileInfo(output).absoluteDir().filePath("fightmovie-XXXXXX"));
 if(!work.isValid())return work.errorString();
 cinema::RenderInfo info;info.rate_num=s.num;info.rate_den=s.den;
 if(s.audio){info.audio=work.filePath("hits.wav");if(!write_wav(info.audio,rep.duration,p.hit_times))return QObject::tr("Cannot write the hit-sound track.");}
 QElapsedTimer clock;clock.start();
 auto source=[&](int k){
  const auto img=render(k);if(int(rep.frame_hashes.size())==k)rep.frame_hashes.push_back(QCryptographicHash::hash(QByteArrayView(img.constBits(),img.sizeInBytes()),QCryptographicHash::Sha256));return img;};
 auto error=cinema::encode_frames(output,s.size,rep.frames,source,info,[](int,const QString&){});
 rep.export_ms=double(clock.elapsed());rep.codec=info.codec;
 if(!error.isEmpty())return error;
 clock.restart();
 // Timestamps: one frame every den/num seconds, none missing or repeated.
 {
  QProcess probe;
  probe.start(cinema::media_tool("ffprobe"),{"-v","error","-select_streams","v:0","-show_entries","stream=time_base:frame=best_effort_timestamp","-of","json",output});
  if(!probe.waitForFinished(120000)||probe.exitCode())return QObject::tr("Could not read frame timestamps.");
  const auto json=QJsonDocument::fromJson(probe.readAllStandardOutput()).object();
  const auto tb=json["streams"].toArray().at(0).toObject()["time_base"].toString().split('/');
  const auto frames=json["frames"].toArray();
  const double tbNum=tb.value(0).toDouble(),tbDen=tb.value(1).toDouble();
  bool exact=frames.size()==rep.frames&&tbNum>0&&tbDen>0;
  const qint64 first=exact?frames.at(0).toObject()["best_effort_timestamp"].toVariant().toLongLong():0;
  for(int k=0;exact&&k<frames.size();++k){
   const qint64 pts=frames.at(k).toObject()["best_effort_timestamp"].toVariant().toLongLong()-first;
   const double expected=double(k)*s.den/s.num*tbDen/tbNum;
   exact=std::abs(double(pts)-expected)<0.5;
  }
  rep.timestamps_exact=exact;
 }
 // Every frame: decode and compare with a fresh render of the same frame.
 {
  QProcess dec;
  dec.start(cinema::media_tool("ffmpeg"),{"-v","error","-i",output,"-map","0:v:0","-f","rawvideo","-pix_fmt","rgb24","pipe:1"});
  if(!dec.waitForStarted())return QObject::tr("Could not start the decoder.");
  const qsizetype frameBytes=qsizetype(s.size.width())*s.size.height()*3;
  // Known limit (review): PSNR against each frame's own source can't see a
  // swap of two near-identical neighbours; frame count and exact timestamps
  // catch drops and repeats, and frames reach the encoder strictly in order.
  QByteArray buf;int k=0;double worst=99;bool hashesMatch=true;
  current=0;
  while(k<rep.frames){
   if(buf.size()<frameBytes){if(!dec.waitForReadyRead(60000)&&dec.bytesAvailable()==0)break;buf+=dec.readAll();continue;}
   const auto img=render(k);
   hashesMatch&=QCryptographicHash::hash(QByteArrayView(img.constBits(),img.sizeInBytes()),QCryptographicHash::Sha256)==rep.frame_hashes[std::size_t(k)];
   worst=std::min(worst,psnr(reinterpret_cast<const uchar*>(buf.constData()),img.constBits(),frameBytes));
   buf.remove(0,frameBytes);++k;
  }
  dec.waitForFinished(60000);
  buf+=dec.readAll();
  rep.every_frame_decoded=k==rep.frames&&buf.isEmpty()&&hashesMatch&&worst>=30;
  rep.min_psnr=worst;
 }
 // Audio: hit-sound onsets against the hit times.
 if(s.audio){
  QProcess dec;
  dec.start(cinema::media_tool("ffmpeg"),{"-v","error","-i",output,"-map","0:a:0","-f","s16le","-ac","1","-ar","48000","pipe:1"});
  if(!dec.waitForFinished(120000)||dec.exitStatus()!=QProcess::NormalExit||dec.exitCode())return QObject::tr("Could not decode the audio track.");
  const auto pcm=dec.readAllStandardOutput();
  const auto* x=reinterpret_cast<const qint16*>(pcm.constData());const auto n=pcm.size()/2;
  std::vector<double> onsets;qsizetype quiet=4800;
  // A new onset needs 50 ms of quiet after a 30 ms beep: beeps that start
  // less than 80 ms apart are one onset, on both sides of the comparison.
  for(qsizetype i=0;i<n;++i){if(std::abs(x[i])>8000){if(quiet>=2400)onsets.push_back(double(i)/48000);quiet=0;}else ++quiet;}
  double worst=0;
  std::vector<double> expected=p.hit_times;std::sort(expected.begin(),expected.end());
  // Same rule as the detector, on the same integer sample positions.
  std::vector<double> merged;long long lastStart=-1;
  for(double t:expected){const long long at=std::llround(t*48000);if(lastStart<0||at-lastStart>=2400+1440-7)merged.push_back(t);lastStart=at;}
  bool ok=onsets.size()==merged.size(); // no hits: silence expected and found
  for(std::size_t i=0;ok&&i<merged.size();++i)worst=std::max(worst,std::abs(onsets[i]-merged[i])*1000);
  rep.max_audio_offset_ms=worst;
  // Within one frame, and every beep (30 ms) fits before the end.
  rep.audio_in_sync=ok&&worst<=1000.0*s.den/s.num&&(merged.empty()||merged.back()+0.03<=rep.duration);
 }
 rep.verify_ms=double(clock.elapsed());
 view.set_caption({});
 return {};
}
}
