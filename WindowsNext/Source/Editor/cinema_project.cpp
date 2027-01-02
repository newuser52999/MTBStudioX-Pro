#include "cinema_project.hpp"
#include "cinema_renderer.hpp"
#include "cinema_materials.hpp"
#include "cinema_outfit.hpp"
#include "editor_document.hpp"
#include "../Core/path_within.hpp"
#ifdef _WIN32
#include "../Core/windows_video_reader.hpp"
#endif
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace mtb::editor::cinema {
namespace {
using namespace sim_make;
constexpr qint64 limit=128ll*1024*1024;

QString stage(EditorDocument& doc,const Recipe* recipe,const QByteArray& glb,
              const QString& film,quint64 duration,quint64* model_id){
 if(!doc.is_open()||doc.path().isEmpty())return QObject::tr("Save the project before importing a take.");
 QDir root(doc.folder());
 const auto canonical=root.canonicalPath();
 if(canonical.isEmpty())return QObject::tr("Missing project directory.");
 // Create each level only after checking its parent. Project files may
 // have come from other machines and contain redirected asset directories.
 for(const QString& part:{QString("Assets"),QString("Assets/Cinema")}){
  if(!root.mkpath(part)||!path_is_within(to_path(QDir(root.absoluteFilePath(part)).canonicalPath()),to_path(canonical)))
   return QObject::tr("Cannot create a local cinema directory.");
 }
 QTemporaryDir take(root.absoluteFilePath("Assets/Cinema/Take-XXXXXX"));
 if(!take.isValid())return take.errorString();
 auto record=[&](AssetKind kind,const QString& name,const QString& file,const QByteArray& hash){
  AssetRecord asset;
  asset.engine=doc.session().setup().engine;asset.kind=kind;asset.state=AssetState::Imported;
  asset.relative_source=root.relativeFilePath(file).toStdString();
  asset.logical_name=(name.left(24)+" "+QFileInfo(take.path()).fileName()).toStdString();
  asset.content_hash=hash.toHex().toStdString();
  return asset;
 };
 AssetRecord model,video;
 if(recipe){
  QSaveFile out(take.filePath("character.glb"));
  if(glb.isEmpty()||glb.size()>limit||!out.open(QIODevice::WriteOnly)||out.write(glb)!=glb.size()||!out.commit())
   return QObject::tr("Cannot store the animated model.");
  model=record(AssetKind::Character,recipe->name,out.fileName(),QCryptographicHash::hash(glb,QCryptographicHash::Sha256));
 }
 if(!film.isEmpty()){
  QFile source(film);
  const auto path=take.filePath("preview.mp4");
  if(!QFileInfo(film).isFile()||source.size()<=0||source.size()>limit||!source.copy(path))
   return QObject::tr("Cannot copy the MP4 to the project (128 MiB limit).");
  QFile local(path);
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if(!local.open(QIODevice::ReadOnly)||local.size()>limit||!hash.addData(&local))
   return QObject::tr("Cannot verify the project video copy.");
  video=record(AssetKind::Video,recipe?recipe->name+" film":QFileInfo(film).completeBaseName(),path,hash.result());
 }
 auto& session=doc.session();
 const bool ok=doc.apply(QObject::tr("Insert cinema take"),[&]{
  if(recipe){
   model.id=doc.next_asset_id();
   if(!session.register_character_glb(std::vector<unsigned char>(glb.begin(),glb.end()),model))return false;
   doc.state()["cinema"]=recipe->settings();
  }
  if(film.isEmpty())return true;
  video.id=doc.next_asset_id();
  if(!session.add_asset(video))return false;
  std::uint64_t id=1,start=0;
  for(const auto& clip:session.media_timeline().clips()){
   id=std::max(id,clip.id+1);
   if(clip.kind==MediaClipKind::Video)start=std::max(start,clip.end_ms());
  }
  auto add=[&](std::uint64_t first,std::uint64_t end){
   return session.add_media_clip({id++,1,video.id,MediaClipKind::Video,start+first,first,end-first,{}});
  };
  if(!recipe)return add(0,duration);
  // Quantize absolute frame boundaries once, upward to the first ms
  // showing that frame. Neighboring shots share an exact boundary.
  auto ms=[](int frame){return (frame*1000+fps-1)/fps;};
  for(const auto& shot:recipe->cuts)if(!add(ms(shot.start),ms(shot.start+shot.count)))return false;
  return true;
 });
 if(!ok)return doc.last_error();
 // Keep the files for redo and existing project backups.
 take.setAutoRemove(false);
 if(model_id)*model_id=model.id;
 return {};
}
}

QString insert_take(EditorDocument& doc,const Recipe& recipe,const QByteArray& glb,
                    const QString& film,quint64* model_id){
 auto validated=recipe;
 if(!validated.validate())return QObject::tr("Invalid cinema settings.");
 return stage(doc,&validated,glb,film,0,model_id);
}

QString import_movie(EditorDocument& doc,const QString& source){
 const QFileInfo file(source);
 if(!file.isFile()||file.suffix().compare("mp4",Qt::CaseInsensitive)||file.size()<=0||file.size()>limit)
  return QObject::tr("Choose a local MP4 up to 128 MiB.");
 quint64 duration=0;
#ifdef _WIN32
 media::VideoMetadata info;
 if(media::probe_timeline_video(to_path(file.absoluteFilePath()),info))duration=info.duration_ms;
#endif
 // Windows Media Foundation may reject UHD H.264 levels or aligned frames.
 if(!duration){
  QProcess probe;
  probe.start(media_tool("ffprobe"),{"-v","error","-protocol_whitelist","file","-f","mov",
   "-select_streams","v:0","-show_entries","stream=duration",
   "-of","default=nw=1:nk=1",file.absoluteFilePath()});
  if(probe.waitForFinished(10000)&&probe.exitStatus()==QProcess::NormalExit&&!probe.exitCode()){
   const double seconds=probe.readAllStandardOutput().trimmed().toDouble();
   if(seconds>0&&seconds<=86400)duration=quint64(std::ceil(seconds*1000));
  }
 }
 if(!duration)return QObject::tr("Could not decode the video or determine its duration.");
 return stage(doc,nullptr,{},source,duration,nullptr);
}

namespace {
// JSON chunk of a GLB; empty object when the header is not valid.
QJsonObject glb_json(const QByteArray& glb,bool& valid){
 valid=false;
 if(glb.size()<20||!glb.startsWith("glTF"))return {};
 quint32 length=0;
 std::memcpy(&length,glb.constData()+12,4);
 if(glb.mid(16,4)!="JSON"||length>quint32(glb.size()-20))return {};
 QJsonParseError error{};
 const auto json=QJsonDocument::fromJson(glb.mid(20,length),&error);
 valid=error.error==QJsonParseError::NoError&&json.isObject();
 return json.object();
}
QByteArray glb_head(QFile& file){
 // Header plus JSON chunk only; the binary chunk is never read.
 auto head=file.read(20);
 if(head.size()<20)return head;
 quint32 length=0;
 std::memcpy(&length,head.constData()+12,4);
 quint32 total=0;
 std::memcpy(&total,head.constData()+8,4);
 // The header's total must match the file, and a BIN chunk header must
 // follow the JSON and end exactly at the file end (data itself unread).
 if(length>limit||qint64(total)!=file.size()||qint64(length)+28>file.size())return {};
 head+=file.read(length);
 const auto bin=file.read(8);
 if(head.size()!=qsizetype(20+length)||bin.size()!=8||bin.mid(4,4)!=QByteArray("BIN\0",4))return {};
 quint32 binLength=0;
 std::memcpy(&binLength,bin.constData(),4);
 if(quint64(28)+length+binLength!=total)return {};
 return head;
}
}
int glb_outfit_revision(const QByteArray& glb){
 bool valid=false;
 const auto json=glb_json(glb,valid);
 int revision=json.value("asset").toObject().value("extras").toObject().value("mtbOutfitRevision").toInt();
 for(const auto& m:json.value("materials").toArray())
  revision=std::max(revision,m.toObject().value("extras").toObject().value("mtbOutfitRevision").toInt());
 return revision;
}

std::vector<quint64> takes_needing_render(const EditorDocument& doc,std::vector<quint64>* missing){
 const auto current=outfit_signature(doc.character(),doc.state().value("appearance").toObject());
 std::vector<quint64> stale;
 for(const auto& asset:doc.session().assets().records()){
  if(asset.kind!=AssetKind::Character||asset.relative_source.find("Assets/Cinema/")!=0)continue;
  QFile file(doc.absolute_asset_path(asset));
  bool valid=false;
  const auto json=file.open(QIODevice::ReadOnly)?glb_json(glb_head(file),valid):QJsonObject{};
  if(!valid){if(missing)missing->push_back(asset.id);continue;}
  bool studio=false,textured=false;
  for(const auto& m:json.value("materials").toArray()){
   const auto name=m.toObject().value("name").toString();
   textured|=name.startsWith("Outfit ");
   studio|=textured||name==QLatin1String(surfaces[std::size_t(Finish::Studio)].name);
  }
  if(!studio)continue;
  // A textured take without a stamp can't be matched: treat it as stale.
  const auto stamp=json.value("asset").toObject().value("extras").toObject()
                       .value("mtbOutfit").toString(textured?"unstamped":"plain");
  if(stamp!=current)stale.push_back(asset.id);
 }
 return stale;
}
}
