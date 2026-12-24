#include "cinema_renderer.hpp"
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
 GLuint noise=0;
 ~Data(){
  if(gl&&context.makeCurrent(surface)&&noise)gl->glDeleteTextures(1,&noise);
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
  if(!p.addShaderFromSourceCode(QOpenGLShader::Vertex,header+"#define VERTEX\n"+source)||
     !p.addShaderFromSourceCode(QOpenGLShader::Fragment,header+"#define FRAGMENT\n"+source))return false;
  p.bindAttributeLocation("point",0);p.bindAttributeLocation("normal",1);
  p.bindAttributeLocation("color",2);p.bindAttributeLocation("joint",3);p.bindAttributeLocation("surface",4);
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
 attribute(4,offsetof(Vertex,glass),2);
 r.vao.release();
 r.shadow=std::make_unique<Fbo>(512,512);
 QOpenGLFramebufferObjectFormat target;
 target.setAttachment(Fbo::Depth);
 target.setSamples(4);
 r.screen=std::make_unique<Fbo>(size,target);
 if(!r.shadow->isValid()||!r.screen->isValid())return QObject::tr("Could not allocate the cinema frame.");
 gl->glBindTexture(GL_TEXTURE_2D,r.shadow->texture());
 for(auto k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})gl->glTexParameteri(GL_TEXTURE_2D,k,GL_CLAMP_TO_EDGE);
 for(auto k:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER})gl->glTexParameteri(GL_TEXTURE_2D,k,GL_LINEAR);
 std::array<unsigned char,256*256> field{};
 std::mt19937 rng(71);
 for(auto& v:field)v=static_cast<unsigned char>(rng()&255);
 gl->glGenTextures(1,&r.noise);
 gl->glBindTexture(GL_TEXTURE_2D,r.noise);
 gl->glTexImage2D(GL_TEXTURE_2D,0,GL_R8,256,256,0,GL_RED,GL_UNSIGNED_BYTE,field.data());
 gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
 gl->glGenerateMipmap(GL_TEXTURE_2D);
 r.context.doneCurrent();
 return {};
}

QImage Renderer::frame(const Scene& scene,int index){
 auto& r=*d;
 if(index<0||index>=scene.recipe.frames||!r.screen||!r.context.makeCurrent(r.surface))return {};
 auto* gl=r.gl;
 const auto& pose=scene.poses[index];
 QVector3D eye;
 const auto vp=scene.camera(index,eye);
 std::array<QMatrix4x4,52> bones;
 for(size_t j=0;j<bones.size();++j){
  bones[j].translate(pose[j].position);bones[j].rotate(pose[j].rotation);bones[j].translate(-scene.joints[j].bind);
 }
 const QVector3D sun=QVector3D(.89f,.32f,.45f).normalized();
 auto bind=[&](Program& p){
  p.bind();p.setUniformValue("sun",sun);
  if(&p!=&r.actor){p.setUniformValue("travel",pose[0].position.z());p.setUniformValue("scale",scene.scale);}
  if(&p!=&r.land)p.setUniformValueArray("bones[0]",bones.data(),int(bones.size()));
  if(&p!=&r.cast)p.setUniformValue("eye",eye);
 };
 auto draw=[&]{gl->glDrawElements(GL_TRIANGLES,int(scene.indices.size()),GL_UNSIGNED_INT,nullptr);};
 r.vao.bind();
 gl->glDisable(GL_DEPTH_TEST);
 r.shadow->bind();gl->glViewport(0,0,512,512);gl->glClear(GL_COLOR_BUFFER_BIT);
 bind(r.cast);draw();
 r.screen->bind();gl->glViewport(0,0,r.screen->width(),r.screen->height());
 gl->glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,r.noise);
 gl->glActiveTexture(GL_TEXTURE0);gl->glBindTexture(GL_TEXTURE_2D,r.shadow->texture());
 bind(r.land);r.land.setUniformValue("shade",0);r.land.setUniformValue("field",1);
 r.land.setUniformValue("inverseVP",vp.inverted());gl->glDrawArrays(GL_TRIANGLES,0,3);
 gl->glEnable(GL_DEPTH_TEST);bind(r.actor);r.actor.setUniformValue("vp",vp);draw();
 r.vao.release();
 auto image=r.screen->toImage().convertToFormat(QImage::Format_RGB888);
 const bool ok=gl->glGetError()==GL_NO_ERROR;
 r.context.doneCurrent();
 return ok?image:QImage{};
}

QString encode_movie(QOffscreenSurface& surface,const Scene& scene,const QString& output,
                     const std::function<void(int)>& progress){
 const auto encoder=QStandardPaths::findExecutable("ffmpeg");
 const auto probe=QStandardPaths::findExecutable("ffprobe");
 if(encoder.isEmpty()||probe.isEmpty())return QObject::tr("Install FFmpeg with libx264 and ffprobe on PATH to render MP4.");
 const auto size=scene.recipe.size();
 Renderer renderer;
 auto error=renderer.init(surface,scene,size);
 if(!error.isEmpty())return error;
 QProcess process;
 process.start(encoder,{"-nostdin","-v","error","-f","rawvideo","-pixel_format","rgb24",
   "-video_size",QString("%1x%2").arg(size.width()).arg(size.height()),"-framerate",QString::number(fps),
   "-i","pipe:0","-an","-c:v","libx264","-crf","17","-pix_fmt","yuv420p","-movflags","+faststart",output});
 if(!process.waitForStarted())return process.errorString();
 auto abort=[&](QString reason){
  process.kill();process.waitForFinished(5000);
  return reason+" "+QString::fromLocal8Bit(process.readAllStandardError()).left(400);
 };
 for(int i=0;i<scene.recipe.frames;++i){
  if(QThread::currentThread()->isInterruptionRequested())return abort(QObject::tr("Render cancelled."));
  const auto image=renderer.frame(scene,i);
  if(image.isNull()||image.bytesPerLine()!=size.width()*3)return abort(QObject::tr("Rendering failed."));
  const auto bytes=image.sizeInBytes();
  if(process.write(reinterpret_cast<const char*>(image.constBits()),bytes)!=bytes)
   return abort(QObject::tr("Cannot write video frame."));
  // Bound the pipe even if encoding falls behind the GPU.
  while(process.bytesToWrite()>0)
   if(!process.waitForBytesWritten(15000))return abort(QObject::tr("Encoder stopped responding."));
  progress(i+1);
 }
 process.closeWriteChannel();
 if(!process.waitForFinished(60000)||process.exitStatus()!=QProcess::NormalExit||process.exitCode())
  return abort(QObject::tr("Encoding failed."));
 if(QFileInfo(output).size()>128*1024*1024)return QObject::tr("Film exceeds 128 MiB. Choose a lower resolution.");
 process.start(probe,{"-v","error","-count_frames","-show_entries",
  "stream=codec_name,width,height,nb_read_frames,pix_fmt,avg_frame_rate","-of","json",output});
 if(!process.waitForFinished(60000)||process.exitStatus()!=QProcess::NormalExit||process.exitCode())
  return abort(QObject::tr("Video verification failed."));
 const auto streams=QJsonDocument::fromJson(process.readAllStandardOutput()).object()["streams"].toArray();
 if(streams.size()!=1)return QObject::tr("Expected a single video stream.");
 const auto video=streams.at(0).toObject();
 if(video["codec_name"]!="h264"||video["width"].toInt()!=size.width()||
    video["height"].toInt()!=size.height()||video["pix_fmt"]!="yuv420p"||
    video["nb_read_frames"].toString().toInt()!=scene.recipe.frames||video["avg_frame_rate"]!="24/1")
  return QObject::tr("The decoded video does not match the requested film.");
 return {};
}
}
