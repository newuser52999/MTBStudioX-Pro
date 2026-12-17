#include "blueprint_files.hpp"
#include "../AppShell/blueprint_project_runtime.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <sstream>

namespace mtb::editor {
namespace {
const QStringList suffixes={QString(),QStringLiteral(".values"),QStringLiteral(".layout.json")};
QByteArray bytes_of(const QString& file){QFile f(file);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
bool same_graph(const QString& a,const QString& b){
 // Positions may differ; the graph and its values decide.
 return bytes_of(a)==bytes_of(b)&&bytes_of(a+suffixes[1])==bytes_of(b+suffixes[1]);
}
}

int copy_blueprints(const QString& from_project,const QString& to_project,const QString& conflict_name){
 const QDir from(blueprint_folder(from_project)),to(blueprint_folder(to_project));
 if(!from.exists()||QFileInfo(from.absolutePath())==QFileInfo(to.absolutePath()))return 0;
 upgrade_blueprint_values(from_project);
 const auto graphs=from.entryList({QStringLiteral("*.mtbbp")},QDir::Files,QDir::Name);
 if(graphs.isEmpty())return 0;
 if(!QDir().mkpath(to.absolutePath()))return -1;
 int present=0;
 for(const auto& graph:graphs){
  const QString source=from.filePath(graph),stem=graph.chopped(6);
  QString target=to.filePath(graph);
  bool there=false;
  for(int n=1;QFileInfo::exists(target);++n){
   if(same_graph(source,target)){there=true;break;}
   target=to.filePath(n==1?QStringLiteral("%1 (%2).mtbbp").arg(stem,conflict_name):QStringLiteral("%1 (%2 %3).mtbbp").arg(stem,conflict_name).arg(n));
  }
  ++present;
  if(there)continue;
  // Side files first: a graph never appears without its values.
  for(int i=int(suffixes.size())-1;i>=0;--i){
   if(!QFileInfo::exists(source+suffixes[i]))continue;
   QFile::remove(target+suffixes[i]);
   if(!QFile::copy(source+suffixes[i],target+suffixes[i]))return -1;
  }
 }
 return present;
}

void upgrade_blueprint_values(const QString& project_folder){
 const QDir dir(blueprint_folder(project_folder));
 for(const auto& graph:dir.entryList({QStringLiteral("*.mtbbp")},QDir::Files)){
  const QString path=dir.filePath(graph);
  if(QFileInfo::exists(path+suffixes[1])||!QFileInfo::exists(path+suffixes[2]))continue;
  app::blueprint_runtime::NodeValues values;
  for(const auto& v:QJsonDocument::fromJson(bytes_of(path+suffixes[2])).object().value(QStringLiteral("nodes")).toArray()){
   const auto e=v.toObject();const auto id=e.value(QStringLiteral("id")).toInteger();
   if(id>0&&e.contains(QStringLiteral("value")))values[std::uint64_t(id)]=e.value(QStringLiteral("value")).toInteger();
  }
  std::ostringstream out;
  if(!app::blueprint_runtime::save_values(out,values))continue;
  const auto text=out.str();
  QSaveFile f(path+suffixes[1]);
  if(f.open(QIODevice::WriteOnly)&&f.write(text.data(),qint64(text.size()))==qint64(text.size()))f.commit();
 }
}
}
