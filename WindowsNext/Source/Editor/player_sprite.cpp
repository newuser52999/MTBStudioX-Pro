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
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QImageReader>
#include <QSaveFile>
#include <locale>
#include <sstream>

namespace mtb::editor::player {
namespace {
constexpr qint64 max_sheet_bytes=16ll*1024*1024;
// Everything the baked sheet depends on: the whole character model and the
// appearance (review F3: the outfit signature alone missed colour, body,
// hair and skin changes on plain outfits).
QString inputs_hash(const character::CharacterModel& model,const QJsonObject& appearance){
 std::ostringstream out;out.imbue(std::locale::classic());out.precision(17);
 model.save(out);
 QCryptographicHash h(QCryptographicHash::Sha256);
 h.addData(QByteArray::fromStdString(out.str()));
 h.addData(QJsonDocument(appearance).toJson(QJsonDocument::Compact));
 return QString::fromLatin1(h.result().toHex().left(16));
}
// Review F2: only a regular file directly under the project's Assets/Player.
bool confined_sheet(const QString& folder,const QString& relative,QString& absolute){
 if(folder.isEmpty()||!relative.startsWith("Assets/Player/")||relative.contains("..")||relative.contains('\\')||
    QFileInfo(relative).isAbsolute()||relative.count('/')!=2)return false;
 const QDir root(folder);
 const QFileInfo info(root.absoluteFilePath(relative));
 if(info.isSymLink()||!info.isFile()||info.size()<=0||info.size()>max_sheet_bytes)return false;
 const auto players=QDir(root.absoluteFilePath("Assets/Player")).canonicalPath();
 absolute=info.canonicalFilePath();
 return !players.isEmpty()&&!absolute.isEmpty()&&QFileInfo(absolute).absolutePath()==players&&
        path_is_within(to_path(absolute),to_path(root.canonicalPath()));
}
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
   {"inputs",inputs_hash(doc.character(),appearance)},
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
 QString absolute;
 QByteArray bytes;
 if(!confined_sheet(doc.folder(),s.sheet,absolute)){
  note=QObject::tr("%1's player sprite is missing or not a project file (%2). Playing as Explorer; %1 stays selected - use Refresh to rebuild it.").arg(s.name,s.sheet);
  return {};
 }
 QFile file(absolute);
 if(!file.open(QIODevice::ReadOnly)||(bytes=file.read(max_sheet_bytes)).isEmpty()){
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
 const auto stored=doc.state().value("stagePlayer").toObject().value("inputs").toString();
 if(stored!=inputs_hash(doc.character(),doc.state().value("appearance").toObject())){
  if(stale)*stale=true;
  note=QObject::tr("%1 changed in Character Studio after the player sprite was made (outfit revision %2). Use Refresh to update it.").arg(s.name).arg(s.revision);
 }
 return sheet;
}

std::vector<FighterEntry> fight_roster(const EditorDocument& doc){
 std::vector<FighterEntry> out;
 QString note;
 const auto sheet=load_sheet(doc,note);
 const auto s=selection(doc);
 if(!sheet.isNull()){
  QString id=safe_name(s.name).toLower().left(24);
  if(id=="explorer"||id.isEmpty())id="studio-"+id;
  out.push_back({id,s.name,sheet});
 }
 out.push_back({"explorer",QObject::tr("Explorer"),{}});
 for(auto& f:project_fighters(doc)){
  bool taken=false;for(const auto& o:out)taken|=o.id==f.id;
  if(!taken)out.push_back(std::move(f));
 }
 return out;
}

namespace {
const QRegularExpression fighter_id_pattern(QStringLiteral("^[a-z0-9-]{1,32}$"));
bool inside_project(const QDir& root,const QFileInfo& f){
 return f.exists()&&!f.isSymLink()&&f.canonicalFilePath().startsWith(root.canonicalPath()+"/");
}
}

std::vector<FighterEntry> project_fighters(const EditorDocument& doc,QStringList* problems){
 std::vector<FighterEntry> out;
 if(doc.folder().isEmpty())return out;
 const QDir root(doc.folder());const QDir base(root.absoluteFilePath("Assets/Fighters"));
 if(!base.exists()||!inside_project(root,QFileInfo(base.absolutePath())))return out;
 auto problem=[&](const QString& why){if(problems)*problems<<why;};
 for(const auto& dir:base.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::Name)){
  if(out.size()>=64){problem(QObject::tr("More than 64 fighters; the rest are ignored."));break;}
  const QFileInfo file(QDir(dir.absoluteFilePath()).absoluteFilePath("fighter.json"));
  if(!inside_project(root,file)||file.size()>64*1024){problem(QObject::tr("%1: no fighter.json").arg(dir.fileName()));continue;}
  QFile in(file.absoluteFilePath());if(!in.open(QIODevice::ReadOnly))continue;
  const auto o=QJsonDocument::fromJson(in.readAll()).object();
  const QString id=o.value("id").toString();
  if(o.value("format").toString()!="MTB fighter 1"||!fighter_id_pattern.match(id).hasMatch()||id!=dir.fileName()){problem(QObject::tr("%1: fighter.json is not valid").arg(dir.fileName()));continue;}
  FighterEntry f{id,o.value("name").toString().left(40).trimmed(),{},{},o.value("credit").toString().left(120),true};
  if(f.name.isEmpty())f.name=id;
  const QString portrait=o.value("portrait").toString();
  if(!portrait.isEmpty()){
   const QFileInfo pf(QDir(dir.absoluteFilePath()).absoluteFilePath(portrait));
   if(portrait.contains('/')||portrait.contains('\\')||!inside_project(root,pf)||pf.size()>16ll*1024*1024)problem(QObject::tr("%1: portrait missing or too large").arg(id));
   else{
    QImageReader r(pf.absoluteFilePath());r.setAutoTransform(true);const QSize sz=r.size();
    if(!sz.isValid()||sz.width()>8192||sz.height()>8192)problem(QObject::tr("%1: portrait can't be read").arg(id));
    else{if(sz.height()>1024)r.setScaledSize(sz.scaled(QSize(8192,1024),Qt::KeepAspectRatio));f.portrait=r.read();}
   }
  }
  out.push_back(std::move(f));
 }
 return out;
}

QString add_fighter(const EditorDocument& doc,const QString& image,const QString& name,const QString& credit,QString& id){
 if(doc.folder().isEmpty())return QObject::tr("Save the project first.");
 QImageReader r(image);const QSize sz=r.size();
 if(!sz.isValid()||QFileInfo(image).size()>16ll*1024*1024||sz.width()>8192||sz.height()>8192)return QObject::tr("The portrait must be a readable image up to 16 MiB and 8192 px.");
 QString base=name.toLower();base.replace(QRegularExpression("[^a-z0-9]+"),"-");base.remove(QRegularExpression("^-+|-+$"));
 base=base.left(28);if(base.isEmpty())base="fighter";
 const QDir root(doc.folder());root.mkpath("Assets/Fighters");
 id=base;for(int n=2;root.exists("Assets/Fighters/"+id);++n)id=QStringLiteral("%1-%2").arg(base).arg(n);
 const QString folder=root.absoluteFilePath("Assets/Fighters/"+id);
 if(!QDir().mkpath(folder))return QObject::tr("Can't create %1").arg(folder);
 const QString ext=QFileInfo(image).suffix().toLower().left(5);
 const QString portrait="portrait."+(ext.isEmpty()?QStringLiteral("png"):ext);
 if(!QFile::copy(image,QDir(folder).absoluteFilePath(portrait))){QDir(folder).removeRecursively();return QObject::tr("Can't copy the portrait.");}
 QSaveFile out(QDir(folder).absoluteFilePath("fighter.json"));
 const QJsonObject o{{"format","MTB fighter 1"},{"id",id},{"name",name.left(40).trimmed()},{"portrait",portrait},{"credit",credit.left(120)},{"body","stand-in"}};
 if(!out.open(QIODevice::WriteOnly)||out.write(QJsonDocument(o).toJson())<0||!out.commit()){QDir(folder).removeRecursively();return QObject::tr("Can't write fighter.json.");}
 return {};
}
}
