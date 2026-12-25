#include "movie_picture.hpp"
#include "editor_document.hpp"
#include "cinema_renderer.hpp"
#include "../Core/media_timeline_video_sync.hpp"
#include <QFileInfo>
#include <QTimer>
#ifdef _WIN32
#include "../Core/windows_video_preview.hpp"
#endif
#include <QProcess>

namespace mtb::editor {
struct MoviePicture::Decoder {
 // clip follows the timeline. decoder_clip identifies the first clip of
 // an uninterrupted run, so the Windows worker can keep its reader open.
 quint64 clip=0,decoder_clip=0,revision=0,last=0;
 QString path;
#ifdef _WIN32
 media::WindowsVideoPreview preview;
 QTimer poll;
 bool use_ffmpeg=false;
#endif
 QProcess process;
 quint64 decoding=0;
 bool pending=false;
 void next(){
  if(!pending||!clip||process.state()!=QProcess::NotRunning)return;
  pending=false;decoding=revision;
  process.start(cinema::media_tool("ffmpeg"),{"-nostdin","-v","error","-threads","4",
   "-protocol_whitelist","file","-f","mov","-ss",QString::number(last/1000.,'f',3),
   "-i",path,"-frames:v","1","-vf","scale=640:360:force_original_aspect_ratio=decrease",
   "-f","image2pipe","-vcodec","png","pipe:1"});
 }
};

MoviePicture::MoviePicture(QWidget* parent):QLabel(parent),decoder(std::make_unique<Decoder>()){
 setAlignment(Qt::AlignCenter);setObjectName("CinemaPicture");
 setFixedHeight(240);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
 setTextFormat(Qt::PlainText);hide();
 auto show_frame=[this](const QImage& image){
  if(image.isNull()){setText(tr("Video frame unavailable."));return;}
  setPixmap(QPixmap::fromImage(image.scaled(size(),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
 };
 auto& d=*decoder;
#ifdef _WIN32
 d.poll.setInterval(12);
 connect(&d.poll,&QTimer::timeout,this,[this,show_frame]{
  auto& state=*decoder;
  media::WindowsVideoPreview::Result result;
  if(!state.preview.take(result)||result.clip_id!=state.decoder_clip)return;
  state.poll.stop();
  const auto& f=result.frame;
  if(!result.ok||f.pixels.size()!=size_t(f.width)*f.height*4){
   // Decode a scaled frame with the bundled tools when Windows rejects 8K.
   state.use_ffmpeg=true;
   state.pending=true;state.next();return;
  }
  show_frame(QImage(f.pixels.data(),int(f.width),int(f.height),QImage::Format_RGBA8888));
 });
#endif
 connect(&d.process,&QProcess::finished,this,[this,show_frame](int code,QProcess::ExitStatus status){
  auto& state=*decoder;
  const auto png=state.process.readAllStandardOutput();
  state.process.readAllStandardError();
  if(state.clip&&state.decoding==state.revision)
   show_frame(!code&&status==QProcess::NormalExit?QImage::fromData(png,"PNG"):QImage{});
  state.next();
 });
 connect(&d.process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
  if(error==QProcess::FailedToStart)setText(tr("FFmpeg is unavailable. Check the editor installation."));
 });
}
MoviePicture::~MoviePicture(){
 auto& p=decoder->process;
 p.disconnect(this);
 if(p.state()!=QProcess::NotRunning){p.kill();p.waitForFinished(3000);}
}
void MoviePicture::reset(){
 auto& d=*decoder;
 if(d.clip){
#ifdef _WIN32
  d.preview.reset();d.poll.stop();d.use_ffmpeg=false;
#endif
  d.pending=false;
  ++d.revision;d.clip=d.decoder_clip=0;d.path.clear();
 }
 clear();hide();
}
void MoviePicture::position(EditorDocument& doc,quint64 ms,bool seek){
 using namespace sim_make;
 const MediaTimelineClip* active=nullptr;
 const auto& timeline=doc.session().media_timeline();
 for(const auto& c:timeline.clips()){
  if(c.start_ms>ms)break;
  if(c.kind==MediaClipKind::Video&&ms<c.end_ms()&&(!active||c.id<active->id))active=&c;
 }
 if(!active){reset();return;}
 auto& d=*decoder;
 const auto source=active->source_in_ms+ms-active->start_ms;
 if(seek||d.clip!=active->id||source<d.last){
  const auto& assets=doc.session().assets();
  const auto resolved=media::VideoSourceAssetResolver(to_path(doc.folder())).resolve(assets,active->asset_id);
  if(!resolved){reset();show();setText(tr("The video asset is missing or outside the project."));return;}
  const auto path=from_path(resolved.absolute_path);
  const auto* previous=d.clip?timeline.find(d.clip):nullptr;
  if(seek||source<d.last||!previous||d.path!=path||!continues_video_source(*previous,*active)){
   reset();show();
   d.path=path;d.decoder_clip=active->id;++d.revision;
  }
  d.clip=active->id;
 }else if(d.last/16==source/16)return;
 d.last=source;
#ifdef _WIN32
 if(!d.use_ffmpeg&&d.preview.request(to_path(d.path),d.decoder_clip,source,d.revision)){
  if(!d.poll.isActive())d.poll.start();
  return;
 }
#endif
 d.pending=true;d.next();
}
}
