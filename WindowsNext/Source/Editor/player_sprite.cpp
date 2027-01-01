#include "player_sprite.hpp"
#include "cinema_outfit.hpp"
#include "cinema_renderer.hpp"
#include "editor_document.hpp"
#include "../Core/path_within.hpp"
#include <QBuffer>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QDir>
#include <QFile>
#include <QOffscreenSurface>
#include <QPainter>
#include <QSaveFile>

namespace mtb::editor::player {
namespace {
QString safe_name(QString name){
 name.replace(QRegularExpression("[^A-Za-z0-9_-]"),"_");
 return name.left(32).isEmpty()?QStringLiteral("player"):name.left(32);
}
}

QImage bake_sheet(const character::CharacterModel& model,const QJsonObject& appearance,QString& error){
 using namespace cinema;
 auto recipe=[&](const char* gait,const char* shots){
  auto r=Recipe::from(model,{{"palette","studio"},{"gait",gait},{"shots",shots}});
  r.appearance=appearance;
  return r;
 };
 Scene idle,run;
 if(!idle.build(recipe("idle","wide:2"))||!run.build(recipe("run","wide:48"))){
  error=QObject::tr("Could not build the character for the player sprite.");return {};
 }
 QOffscreenSurface surface;
 surface.setFormat(format());
 surface.create();
 Renderer still,moving;
 const QSize size(cell,cell);
 for(auto [renderer,scene]:{std::pair{&still,&idle},std::pair{&moving,&run}}){
  error=renderer->init(surface,*scene,size);
  if(!error.isEmpty())return {};
 }
 QImage sheet(columns*cell,rows*cell,QImage::Format_ARGB32_Premultiplied);
 sheet.fill(Qt::transparent);
 QPainter p(&sheet);
 for(int i=0;i<columns*rows;++i){
  // Twenty consecutive 24 fps frames after the run has settled (~0.83 s).
  const auto image=i==0?still.sprite(idle,0):moving.sprite(run,24+i-1);
  if(image.size()!=size){p.end();error=QObject::tr("The player sprite could not be rendered.");return {};}
  p.drawImage(i%columns*cell,i/columns*cell,image);
 }
 p.end();
 return sheet;
}

Selection selection(const EditorDocument& doc){
 const auto o=doc.state().value("stagePlayer").toObject();
 Selection s;
 s.character=o.value("source").toString()=="character";
 s.name=o.value("name").toString();s.signature=o.value("signature").toString();
 s.sheet=o.value("sheet").toString();s.sha256=o.value("sha256").toString();
 s.revision=o.value("revision").toInt();
 return s;
}

QString select_character(EditorDocument& doc){
 if(!doc.is_open()||doc.path().isEmpty())return QObject::tr("Save the project before choosing a Character Studio player.");
 const auto appearance=doc.state().value("appearance").toObject();
 QString error;
 const auto sheet=bake_sheet(doc.character(),appearance,error);
 if(sheet.isNull())return error;
 QByteArray png;
 {QBuffer b(&png);b.open(QIODevice::WriteOnly);if(!sheet.save(&b,"PNG"))return QObject::tr("Could not encode the player sprite.");}
 const auto signature=cinema::outfit_signature(doc.character(),appearance);
 const auto name=QString::fromStdWString(doc.character().name());
 const auto hash=QCryptographicHash::hash(png,QCryptographicHash::Sha256).toHex();
 const auto relative=QStringLiteral("Assets/Player/%1-%2-%3.png").arg(safe_name(name),signature,QString::fromLatin1(hash.left(8)));
 QDir root(doc.folder());
 if(!root.mkpath("Assets/Player")||!path_is_within(to_path(QDir(root.absoluteFilePath("Assets/Player")).canonicalPath()),to_path(root.canonicalPath())))
  return QObject::tr("Cannot create the project's player folder.");
 QSaveFile out(root.absoluteFilePath(relative));
 if(!out.open(QIODevice::WriteOnly)||out.write(png)!=png.size()||!out.commit())return QObject::tr("Cannot store the player sprite.");
 const bool ok=doc.apply(QObject::tr("Play as %1").arg(name),[&]{
  doc.state()["stagePlayer"]=QJsonObject{{"source","character"},{"name",name},{"signature",signature},
   {"revision",appearance.value("outfitRevision").toInt()},{"sheet",relative},{"sha256",QString::fromLatin1(hash)}};
  return true;
 });
 return ok?QString():doc.last_error();
}

QString select_explorer(EditorDocument& doc){
 if(!doc.state().contains("stagePlayer"))return {};
 return doc.apply(QObject::tr("Play as Explorer"),[&]{doc.state().remove("stagePlayer");return true;})?QString():doc.last_error();
}

QImage load_sheet(const EditorDocument& doc,QString& note,bool* stale){
 note.clear();
 if(stale)*stale=false;
 const auto s=selection(doc);
 if(!s.character)return {};
 QFile file(QDir(doc.folder()).absoluteFilePath(s.sheet));
 QByteArray bytes;
 if(s.sheet.contains("..")||!file.open(QIODevice::ReadOnly)||(bytes=file.readAll()).isEmpty()){
  note=QObject::tr("%1's player sprite is missing (%2). Playing as Explorer; %1 stays selected - use Refresh to rebuild it.").arg(s.name,s.sheet);
  return {};
 }
 if(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()!=s.sha256.toLatin1()){
  note=QObject::tr("%1's player sprite was changed outside the editor. Playing as Explorer; %1 stays selected - use Refresh.").arg(s.name);
  return {};
 }
 QImage sheet;
 if(!sheet.loadFromData(bytes,"PNG")||sheet.size()!=QSize(columns*cell,rows*cell)){
  note=QObject::tr("%1's player sprite cannot be read. Playing as Explorer; %1 stays selected.").arg(s.name);
  return {};
 }
 const auto current=cinema::outfit_signature(doc.character(),doc.state().value("appearance").toObject());
 if(current!=s.signature){
  if(stale)*stale=true;
  note=QObject::tr("%1's outfit changed after the player sprite was made (revision %2). Use Refresh to update it.").arg(s.name).arg(s.revision);
 }
 return sheet;
}
}
