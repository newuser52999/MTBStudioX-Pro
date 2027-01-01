#include "cinema_renderer.hpp"
#include <numeric>
#include "cinema_outfit.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QOpenGLBuffer>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QTemporaryDir>
#include <random>

namespace mtb::editor::cinema {
using Fbo=QOpenGLFramebufferObject;
using Program=QOpenGLShaderProgram;
QSurfaceFormat format(){
 QSurfaceFormat f;
 f.setRenderableType(QSurfaceFormat::OpenGL);
 f.setVersion(3,3);f.setProfile(QSurfaceFormat::CoreProfile);
 return f;
}

struct Renderer::Data {
 QOpenGLContext context;
 QString driver;
 QOffscreenSurface* surface=nullptr;
 QOpenGLFunctions* gl=nullptr;
 Program actor,cast,land;
 QOpenGLVertexArrayObject vao;
 QOpenGLBuffer vertices,indices{QOpenGLBuffer::IndexBuffer};
 std::unique_ptr<Fbo> shadow,screen;
 GLuint noise=0,skin[2]{},outfit[2]{};
 float lidWeight=0;
 std::vector<Vertex> face;
 ~Data(){
  if(gl&&context.makeCurrent(surface)){
   gl->glDeleteTextures(1,&noise);
   gl->glDeleteTextures(2,skin);
   gl->glDeleteTextures(2,outfit);
  }
 }
};
Renderer::Renderer():d(std::make_unique<Data>()){}
Renderer::~Renderer()=default;
QString Renderer::driver()const{return d->driver;}

QString Renderer::init(QOffscreenSurface& surface,const Scene& scene,QSize size){
 auto& r=*d;
 r.surface=&surface;r.context.setFormat(surface.format());
 if(!surface.isValid()||!r.context.create()||!r.context.makeCurrent(&surface)||
    r.context.isOpenGLES()||r.context.format().version()<qMakePair(3,3))
  return QObject::tr("Cinema requires a desktop OpenGL 3.3 driver. GLB export is still available.");
 auto* gl=r.gl=r.context.functions();
 r.driver=QString::fromLatin1(reinterpret_cast<const char*>(gl->glGetString(GL_RENDERER)));
 QFile file(":/editor/cinema.glsl");
 if(!file.open(QIODevice::ReadOnly))return file.errorString();
 const auto source=file.readAll();
 auto compile=[&](Program& p,QByteArray stage){
  const QByteArray header="#version 330\n#define "+stage+"\n";
  if(!p.addShaderFromSourceCode(QOpenGLShader::Vertex,header+"#define VERTEX\n#define WEIGHTED_SKIN\n"+source)||
     !p.addShaderFromSourceCode(QOpenGLShader::Fragment,header+"#define FRAGMENT\n"+source))return false;
  p.bindAttributeLocation("point",0);p.bindAttributeLocation("normal",1);
  p.bindAttributeLocation("color",2);p.bindAttributeLocation("joint",3);p.bindAttributeLocation("surface",4);
  p.bindAttributeLocation("influence",5);p.bindAttributeLocation("cloth",6);
  return p.link();
 };
 if(!compile(r.actor,"ACTOR")||!compile(r.cast,"CAST")||!compile(r.land,"LAND"))
  return QObject::tr("Cinema shader error: %1").arg((r.actor.log()+r.cast.log()+r.land.log()).left(500));
 if(!r.vao.create()||!r.vertices.create()||!r.indices.create())return QObject::tr("Cannot allocate cinema buffers.");
 r.vao.bind();
 r.vertices.bind();r.vertices.allocate(scene.vertices.data(),int(scene.vertices.size()*sizeof(Vertex)));
 r.indices.bind();r.indices.allocate(scene.indices.data(),int(scene.indices.size()*sizeof(quint32)));
 auto attribute=[&](int loc,int offset,int count){
  r.actor.enableAttributeArray(loc);
  r.actor.setAttributeBuffer(loc,GL_FLOAT,offset,count,sizeof(Vertex));
 };
 attribute(0,offsetof(Vertex,position),3);attribute(1,offsetof(Vertex,normal),3);
 attribute(2,offsetof(Vertex,color),3);attribute(3,offsetof(Vertex,joint),1);
 attribute(4,offsetof(Vertex,material),2);attribute(5,offsetof(Vertex,secondary),2);
 attribute(6,offsetof(Vertex,cloth),4);
 r.vao.release();
 // A depth attachment selects the highest blocker along each sun ray.
 r.shadow=std::make_unique<Fbo>(1024,1024,Fbo::Depth);
 QOpenGLFramebufferObjectFormat target;
 target.setAttachment(Fbo::Depth);
 // At 8K four multisamples alone would exceed 1 GiB of color/depth buffers.
 target.setSamples(size.height()>2160?0:4);
 r.screen=std::make_unique<Fbo>(size,target);
 if(!r.shadow->isValid()||!r.screen->isValid())return QObject::tr("Could not allocate the cinema frame.");
 gl->glBindTexture(GL_TEXTURE_2D,r.shadow->texture());
 for(auto k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})gl->glTexParameteri(GL_TEXTURE_2D,k,GL_CLAMP_TO_EDGE);
 for(auto k:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER})gl->glTexParameteri(GL_TEXTURE_2D,k,GL_NEAREST);
 std::array<unsigned char,256*256> field{};
 std::mt19937 rng(71);
 for(auto& v:field)v=static_cast<unsigned char>(rng()&255);
 gl->glGenTextures(1,&r.noise);
 gl->glBindTexture(GL_TEXTURE_2D,r.noise);
 gl->glTexImage2D(GL_TEXTURE_2D,0,GL_R8,256,256,0,GL_RED,GL_UNSIGNED_BYTE,field.data());
 gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
 gl->glGenerateMipmap(GL_TEXTURE_2D);
 if(scene.recipe.portrait){
  gl->glGenTextures(2,r.skin);
  for(int i=0;i<2;++i){
   const QImage map(i?":/editor/skin-normal.jpg":":/editor/skin.jpg");
   if(map.isNull())return QObject::tr("Could not load the portrait textures.");
   const auto data=map.convertToFormat(QImage::Format_RGBA8888);
   gl->glBindTexture(GL_TEXTURE_2D,r.skin[i]);
   gl->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,data.width(),data.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,data.constBits());
   gl->glGenerateMipmap(GL_TEXTURE_2D);
  }
 }
 if(!scene.outfit.empty()){
  // The same generated images the GLB embeds (cinema_outfit.hpp).
  gl->glGenTextures(2,r.outfit);
  for(int i=0;i<2;++i){
   const auto data=outfit_texture(scene.recipe.model,scene.recipe.appearance,i+1).convertToFormat(QImage::Format_RGBA8888);
   gl->glBindTexture(GL_TEXTURE_2D,r.outfit[i]);
   gl->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,data.width(),data.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,data.constBits());
   for(auto k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})gl->glTexParameteri(GL_TEXTURE_2D,k,GL_REPEAT);
   gl->glGenerateMipmap(GL_TEXTURE_2D);
  }
 }
 r.context.doneCurrent();
 return {};
}

QImage Renderer::frame(const Scene& scene,int index){return render(scene,index,nullptr,nullptr);}

QImage Renderer::sprite(const Scene& scene,int index,float fill,float feet){
 if(index<0||index>=int(scene.poses.size())||!d->screen)return {};
 // Look along +x so forward travel (+z) is screen-right; follow the root.
 const auto root=scene.poses[index][0].position;
 const float tall=1.9f*scene.scale/fill;           // world units covered by the image height
 const float aspect=float(d->screen->width())/d->screen->height();
 const QVector3D focus(0,0,root.z());
 const QVector3D eye=focus-QVector3D(10*scene.scale,0,0);
 QMatrix4x4 vp;
 // Ground (y = 0) sits `feet` of the way down the image.
 const float bottom=-(1-feet)*tall,top=bottom+tall;
 vp.ortho(-tall*aspect/2,tall*aspect/2,bottom,top,.1f,40*scene.scale);
 vp.lookAt(eye,focus,{0,1,0});
 return render(scene,index,&vp,&eye);
}

QImage Renderer::render(const Scene& scene,int index,const QMatrix4x4* camera,const QVector3D* fixedEye){
 auto& r=*d;
 if(index<0||index>=int(scene.poses.size())||(!camera&&index>=scene.recipe.frames)||!r.screen||!r.context.makeCurrent(r.surface))return {};
 auto* gl=r.gl;
 const auto& pose=scene.poses[index];
 QVector3D eye;
 const auto vp=camera?*camera:scene.camera(index,eye);
 if(fixedEye)eye=*fixedEye;
 std::array<QMatrix4x4,52> bones;
 for(size_t j=0;j<bones.size();++j){
  bones[j].translate(pose[j].position);bones[j].rotate(pose[j].rotation);bones[j].translate(-scene.joints[j].bind);
 }
 const QVector3D sun=QVector3D(.89f,.32f,.45f).normalized();
 auto bind=[&](Program& p){
  p.bind();p.setUniformValue("sun",sun);
  p.setUniformValue("travel",pose[0].position.z());p.setUniformValue("scale",scene.scale);
  if(&p!=&r.land)p.setUniformValueArray("bones[0]",bones.data(),int(bones.size()));
  if(&p!=&r.cast)p.setUniformValue("eye",eye);
 };
 auto draw=[&]{gl->glDrawElements(GL_TRIANGLES,int(scene.indices.size()),GL_UNSIGNED_INT,nullptr);};
 r.vao.bind();
 const float weight=scene.blink(index);
 if(!scene.blinkOffsets.empty()&&weight!=r.lidWeight){
  const auto start=scene.vertices.begin()+scene.skinStart;
  r.face.assign(start,start+scene.blinkOffsets.size());
  for(std::size_t i=0;i<r.face.size();++i)r.face[i].position+=scene.blinkOffsets[i]*weight;
  r.vertices.bind();
  r.vertices.write(int(scene.skinStart*sizeof(Vertex)),r.face.data(),int(r.face.size()*sizeof(Vertex)));
  r.lidWeight=weight;
 }
 gl->glEnable(GL_DEPTH_TEST);
 r.shadow->bind();gl->glViewport(0,0,r.shadow->width(),r.shadow->height());
 gl->glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 bind(r.cast);draw();
 gl->glDisable(GL_DEPTH_TEST);
 r.screen->bind();gl->glViewport(0,0,r.screen->width(),r.screen->height());
 gl->glClearColor(0,0,0,0);
 gl->glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,r.noise);
 gl->glActiveTexture(GL_TEXTURE0);gl->glBindTexture(GL_TEXTURE_2D,r.shadow->texture());
 if(!camera){ // sprites: no ground or sky, so the background stays transparent
  bind(r.land);r.land.setUniformValue("shade",0);r.land.setUniformValue("field",1);
  r.land.setUniformValue("inverseVP",vp.inverted());gl->glDrawArrays(GL_TRIANGLES,0,3);
 }
 gl->glEnable(GL_DEPTH_TEST);bind(r.actor);r.actor.setUniformValue("vp",vp);
 r.actor.setUniformValue("outfitOn",r.outfit[0]!=0);
 if(r.outfit[0]){
  for(int i=0;i<2;++i){gl->glActiveTexture(GL_TEXTURE4+i);gl->glBindTexture(GL_TEXTURE_2D,r.outfit[i]);}
  r.actor.setUniformValue("outfitTop",4);r.actor.setUniformValue("outfitBottoms",5);
  gl->glActiveTexture(GL_TEXTURE0);
 }
 if(scene.recipe.portrait){
  for(int i=0;i<2;++i){
   gl->glActiveTexture(GL_TEXTURE2+i);gl->glBindTexture(GL_TEXTURE_2D,r.skin[i]);
   r.actor.setUniformValue(i?"skinNormal":"skinMap",2+i);
  }
  gl->glActiveTexture(GL_TEXTURE0);
 }
 r.actor.setUniformValue("shade",0);r.actor.setUniformValue("field",1);draw();
 r.vao.release();
 auto image=camera?r.screen->toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied)
                  :r.screen->toImage().convertToFormat(QImage::Format_RGB888);
 const bool ok=gl->glGetError()==GL_NO_ERROR;
 r.context.doneCurrent();
 return ok?image:QImage{};
}

bool RenderInfo::hardware()const{
 const auto name=driver.toLower();
 for(const auto* cpu:{"llvmpipe","softpipe","swrast","software","swiftshader","basic render","warp","gdi generic","virtualbox","vmware","virgl"})
  if(name.contains(cpu))return false;
 for(const auto* gpu:{"nvidia","geforce","quadro","radeon","amd","intel","arc(tm)","adreno"})
  if(name.contains(gpu))return true;
 return false;
}

QString media_tool(const QString& name){
#ifdef _WIN32
 // Never search the project, current directory or PATH for Windows helpers.
 const QDir app(QCoreApplication::applicationDirPath());
 const QFileInfo file(app.filePath("media/"+name+".exe"));
 return file.isFile()&&file.isExecutable()?file.absoluteFilePath():QString{};
#else
 return QStandardPaths::findExecutable(name);
#endif
}

namespace {
QStringList codec_options(const QString& codec,QSize size){
 if(codec=="libx264"){
  QStringList args{"-c:v",codec,"-crf","17","-pix_fmt","yuv420p"};
  if(size.height()>=2160){
   // Bound lookahead and rate for UHD, including a 30 s take under 128 MiB.
   args<<"-preset"<<"veryfast"<<"-threads"<<"4"<<"-x264-params"<<"ref=2:rc-lookahead=6:keyint=24"
       <<"-maxrate"<<"32M"<<"-bufsize"<<"32M";
  }
  return args;
 }
 const QString bitrate=size.height()>=2160?"30M":size.height()>=1440?"20M":"12M";
 return {"-c:v",codec,"-b:v",bitrate,"-pix_fmt","nv12"};
}

QString choose_encoder(const QString& exe,const QString& dimensions,QSize size,const RenderInfo& info){
#ifdef _WIN32
 if(info.hardware()){
  QStringList candidates{"h264_nvenc","h264_qsv","h264_amf"};
  if(info.driver.contains("Intel",Qt::CaseInsensitive))candidates.move(1,0);
  else if(info.driver.contains("Radeon",Qt::CaseInsensitive)||info.driver.contains("AMD",Qt::CaseInsensitive))
   candidates.move(2,0);
  // A listed encoder can be missing its driver or reject UHD. Encode a
  // frame at the actual size before committing to a hardware session.
  for(const auto& codec:candidates){
   if(QThread::currentThread()->isInterruptionRequested())break;
   QProcess check;
   QStringList args{"-nostdin","-v","error","-f","lavfi","-i","color=size="+dimensions+":rate=24,format=rgb24",
                    "-frames:v","1","-an"};
   args+=codec_options(codec,size);
   args<< "-f"<<"null"<<"-";
   check.start(exe,args);
   if(!check.waitForFinished(10000)){check.kill();check.waitForFinished(2000);continue;}
   if(check.exitStatus()==QProcess::NormalExit&&check.exitCode()==0)return codec;
  }
 }
#else
 Q_UNUSED(exe)
 Q_UNUSED(dimensions)
 Q_UNUSED(size)
 Q_UNUSED(info)
#endif
 return "libx264";
}

using FrameSource=std::function<QImage(int)>;
using Progress=std::function<void(int,const QString&)>;

QString encode_attempt(const QString& encoder,const QString& probe,const QString& output,
                       QSize size,int frames,const FrameSource& frame,const Progress& progress,
                       const RenderInfo& info,bool& retryable){
 const auto dimensions=QString("%1x%2").arg(size.width()).arg(size.height());
 progress(0,info.codec);
 QProcess process;
 QStringList args{"-nostdin","-v","error","-f","rawvideo","-pixel_format","rgb24",
   "-video_size",dimensions,"-framerate",info.rate_den==1?QString::number(info.rate_num):QString("%1/%2").arg(info.rate_num).arg(info.rate_den),"-i","pipe:0"};
 if(info.audio.isEmpty())args<<"-an";
 else args<<"-i"<<info.audio<<"-map"<<"0:v"<<"-map"<<"1:a"<<"-c:a"<<"aac"<<"-b:a"<<"160k";
 args+=codec_options(info.codec,size);
 args<<"-movflags"<<"+faststart"<<output;
 process.start(encoder,args);
 if(!process.waitForStarted())return process.errorString();
 auto abort=[&](QString reason,bool encoder_error=false){
  retryable=encoder_error;
  if(process.state()!=QProcess::NotRunning){process.kill();process.waitForFinished(5000);}
  return reason+" "+QString::fromLocal8Bit(process.readAllStandardError()).left(400);
 };
 for(int i=0;i<frames;++i){
  if(QThread::currentThread()->isInterruptionRequested())return abort(QObject::tr("Render cancelled."));
  const auto image=frame(i);
  if(image.size()!=size||image.format()!=QImage::Format_RGB888||image.bytesPerLine()!=size.width()*3)return abort(QObject::tr("Rendering failed."));
  const auto bytes=image.sizeInBytes();
  if(process.write(reinterpret_cast<const char*>(image.constBits()),bytes)!=bytes)
   return abort(QObject::tr("Cannot write video frame."),true);
  // Bound the pipe even if encoding falls behind the GPU.
  while(process.bytesToWrite()>0)
   if(!process.waitForBytesWritten(15000))return abort(QObject::tr("Encoder stopped responding."),true);
  progress(i+1,info.codec);
 }
 process.closeWriteChannel();
 if(!process.waitForFinished(60000)||process.exitStatus()!=QProcess::NormalExit||process.exitCode())
  return abort(QObject::tr("Encoding failed."),true);
 if(QFileInfo(output).size()>128*1024*1024)return QObject::tr("Film exceeds 128 MiB. Choose a lower resolution.");
 process.start(probe,{"-v","error","-threads","4","-count_frames","-show_entries",
  "stream=codec_type,codec_name,width,height,nb_read_frames,pix_fmt,avg_frame_rate","-of","json",output});
 if(!process.waitForFinished(60000)||process.exitStatus()!=QProcess::NormalExit||process.exitCode())
  return abort(QObject::tr("Video verification failed."),true);
 if(!process.readAllStandardError().trimmed().isEmpty())
  return abort(QObject::tr("The decoder reported a damaged video stream."),true);
 const auto streams=QJsonDocument::fromJson(process.readAllStandardOutput()).object()["streams"].toArray();
 if(streams.size()!=(info.audio.isEmpty()?1:2))return abort(info.audio.isEmpty()?QObject::tr("Expected a single video stream."):QObject::tr("Expected one video and one audio stream."),true);
 QJsonObject video;
 for(const auto& st:streams)if(st.toObject()["codec_type"]=="video")video=st.toObject();
 if(video["codec_name"]!="h264"||video["width"].toInt()!=size.width()||
    video["height"].toInt()!=size.height()||video["pix_fmt"]!="yuv420p"||
    video["nb_read_frames"].toString().toInt()!=frames||video["avg_frame_rate"]!=QString("%1/%2").arg(info.rate_num/std::gcd(info.rate_num,info.rate_den)).arg(info.rate_den/std::gcd(info.rate_num,info.rate_den)))
  return abort(QObject::tr("The decoded video does not match the requested film."),true);
 return {};
}

// A successful one-frame probe does not guarantee the driver will accept a
// full encode. Keep each attempt private until all frames have been decoded.
QString write_film(const QString& encoder,const QString& probe,const QString& output,
                   QSize size,int frames,const FrameSource& frame,const Progress& progress,
                   RenderInfo& info){
 QTemporaryDir staging(QFileInfo(output).absoluteDir().filePath("encode-XXXXXX"));
 if(!staging.isValid())return staging.errorString();
 auto path=staging.filePath("first.mp4");
 bool retryable=false;
 auto error=encode_attempt(encoder,probe,path,size,frames,frame,progress,info,retryable);
 if(QThread::currentThread()->isInterruptionRequested())return QObject::tr("Render cancelled.");
 if(!error.isEmpty()&&retryable&&info.codec!="libx264"){
  info.fallback=info.codec+": "+error.simplified();
  QFile::remove(path); // Free space held by an incomplete hardware encode.
  info.codec="libx264";
  path=staging.filePath("retry.mp4");
  error=encode_attempt(encoder,probe,path,size,frames,frame,progress,info,retryable);
  if(QThread::currentThread()->isInterruptionRequested())return QObject::tr("Render cancelled.");
  if(!error.isEmpty())return info.fallback+" / libx264: "+error;
 }
 if(!error.isEmpty())return error;
 QFile film(path);
 if(!film.rename(output))return film.errorString();
 return {};
}
}

QString encode_frames(const QString& output,QSize size,int frames,const std::function<QImage(int)>& frame,
                      RenderInfo& info,const std::function<void(int,const QString&)>& progress){
 const auto encoder=media_tool("ffmpeg"),probe=media_tool("ffprobe");
 if(encoder.isEmpty()||probe.isEmpty())return QObject::tr("FFmpeg and ffprobe are needed to export MP4.");
 if(info.rate_num<=0||info.rate_den<=0||frames<=0||size.isEmpty())return QObject::tr("Invalid export settings.");
 info.codec=choose_encoder(encoder,QString("%1x%2").arg(size.width()).arg(size.height()),size,info);
 return write_film(encoder,probe,output,size,frames,frame,progress,info);
}

QString encode_movie(QOffscreenSurface& surface,const Scene& scene,const QString& output,
                     RenderInfo& info,const std::function<void(int,const QString&)>& progress){
 info={};
 const auto encoder=media_tool("ffmpeg");
 const auto probe=media_tool("ffprobe");
#ifdef _WIN32
 if(encoder.isEmpty()||probe.isEmpty())return QObject::tr("Missing media/ffmpeg.exe or media/ffprobe.exe. Repair the editor installation or extract the entire portable ZIP.");
#else
 if(encoder.isEmpty()||probe.isEmpty())return QObject::tr("Install FFmpeg with libx264 and ffprobe on PATH to render MP4.");
#endif
 const auto size=scene.recipe.size();
 Renderer renderer;
 auto error=renderer.init(surface,scene,size);
 if(!error.isEmpty())return error;
 info.driver=renderer.driver();
 const auto dimensions=QString("%1x%2").arg(size.width()).arg(size.height());
 info.codec=choose_encoder(encoder,dimensions,size,info);
 return write_film(encoder,probe,output,size,scene.recipe.frames,
                   [&](int i){return renderer.frame(scene,i);},progress,info);
}

bool test_encoder_recovery(QString& report){
 const auto encoder=media_tool("ffmpeg"),probe=media_tool("ffprobe");
#ifndef _WIN32
 if(encoder.isEmpty()||probe.isEmpty())return true;
#endif
 if(encoder.isEmpty()||probe.isEmpty())return false;
 QTemporaryDir dir;
 if(!dir.isValid())return false;
 const auto output=dir.filePath("short clip.mp4");
 // Exercise the real FFmpeg pipe without requiring an available hardware codec.
 RenderInfo info;
 info.codec="missing_encoder_for_self_test";
 QStringList attempts;
 const auto progress=[&](int n,const QString& codec){if(n==0)attempts<<codec;};
 const QSize size(64,48);
 auto frame=[&](int n){
  QImage image(size,QImage::Format_RGB888);
  image.fill(n%2?Qt::red:Qt::green);
  return image;
 };
 const auto error=write_film(encoder,probe,output,size,3,frame,progress,info);
 if(!error.isEmpty()||info.fallback.isEmpty()||info.codec!="libx264"||
    attempts!=QStringList{"missing_encoder_for_self_test","libx264"}||QFileInfo(output).size()<=0){
  report+="Cinema encoder recovery failed: "+error+"\n";return false;
 }
 // A failed GL frame is not an encoder error. Never mask it by retrying.
 attempts.clear();
 info.codec="missing_encoder_for_self_test";
 info.fallback.clear();
 const auto bad=dir.filePath("failed.mp4");
 if(write_film(encoder,probe,bad,size,3,[](int){return QImage{};},progress,info).isEmpty()||
    attempts.size()!=1||!info.fallback.isEmpty()||QFileInfo::exists(bad))return false;
 report+="Cinema: failed encoder recovered, decoded 3 frames and rejected a failed render\n";
 return true;
}
}
