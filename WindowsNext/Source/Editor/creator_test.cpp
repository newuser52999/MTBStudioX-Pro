// --creator-test <folder>: drives Character Studio's own widgets to design an
// original fighter with a procedural outfit texture, stores two takes, then
// checks revisions, stale takes, undo/redo, a missing file, a simulated
// interrupted save and a clean reopen. Writes GLBs and a log into <folder>
// for the independent Python inspector (tools/inspect_fighter_glb.py).
#include "character_panel.hpp"
#include "cinema_dialog.hpp"
#include "cinema_outfit.hpp"
#include "cinema_project.hpp"
#include "editor_document.hpp"
#include "editor_views.hpp"
#include "glb_mesh.hpp"
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QUndoStack>

namespace mtb::editor::cinema {
int creator_test(const QString& output){
 QDir root(output);
 if(output.isEmpty()||!root.mkpath("."))return 1;
 QFile report(root.absoluteFilePath("creator-test.txt"));
 if(!report.open(QIODevice::WriteOnly|QIODevice::Truncate))return 2;
 QTextStream log(&report);
 int failures=0;
 auto check=[&](bool ok,const char* what){log<<(ok?"PASS ":"FAIL ")<<what<<Qt::endl;failures+=!ok;return ok;};
 auto sha=[](const QByteArray& b){return QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex();};
 auto read=[](const QString& p){QFile f(p);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};

 EditorDocument doc;
 NewProjectSpec spec;
 spec.name="Fighter";spec.parent_folder=root.absoluteFilePath("project");spec.framework=Framework::Movie;
 QDir().mkpath(spec.parent_folder);
 if(!check(doc.create(spec),"create Movie project"))return 3;
 CharacterView view;
 CharacterPanel panel(doc,view);
 panel.refresh();
 auto combo=[&](const char* name,const QString& data){
  auto* box=panel.findChild<QComboBox*>(name);
  const int i=box?box->findData(data):-1;
  if(i<0)return false;
  box->setCurrentIndex(i);
  return true;
 };
 // An original fighter: "Kestrel", tied-back hair, sleeveless top, cargo
 // bottoms, high tops; chevron outfit texture from her own dyes.
 check(doc.character().set_name(L"Kestrel"),"name the fighter");
 auto piece=[&](character::Slot slot,const QString& id){return combo(qPrintable(QString("Piece%1").arg(unsigned(slot))),id);};
 check(piece(character::Slot::Hair,"Ponytail"),"Character Studio: hair");
 check(piece(character::Slot::Upper,"Vest"),"Character Studio: top");
 check(combo(qPrintable(QString("Piece%1").arg(unsigned(character::Slot::Lower))),"Cargo"),"Character Studio: bottoms");
 check(combo(qPrintable(QString("Piece%1").arg(unsigned(character::Slot::Shoes))),"High tops"),"Character Studio: footwear");
 doc.apply("Fighter colours",[&]{
  auto o=doc.state().value("appearance").toObject();
  o["top"]="#8E1F2B";o["trim"]="#E8C04A";o["bottom"]="#23262E";
  doc.state()["appearance"]=o;return true;
 });
 check(combo("OutfitPattern","chevron"),"Character Studio: outfit texture chevron");
 const auto appearance=[&]{return doc.state().value("appearance").toObject();};
 check(appearance().value("outfitRevision").toInt()==1,"outfit revision 1");

 auto take=[&](const QString& shots,quint64& id)->QByteArray{
  auto r=Recipe::from(doc.character(),{{"palette","studio"},{"gait","journey"}});
  r.appearance=appearance();r.shots=shots;
  Scene scene;
  if(!scene.build(r))return {};
  const auto glb=scene.glb();
  if(!insert_take(doc,scene.recipe,glb,{},&id).isEmpty())return {};
  return glb;
 };
 if(!check(doc.save(),"save before takes"))return 4;
 quint64 first=0,second=0;
 const auto glb1=take("wide:24,portrait:24",first);
 check(!glb1.isEmpty()&&first,"take 1 stored");
 check(glb1.contains("TEXCOORD_0")&&glb1.contains("image/png")&&
       glb1.contains("\"mtbShading\":\"vertex colour\"")&&!glb1.contains("CC BY 3.0"),
       "take 1 GLB: PNG texture, UVs, vertex-colour label, no portrait credit");
 // Correction check (bottoms were textured with the Top dye): each garment
 // keeps its own dye under the pattern.
 check(glb1.contains("\"Outfit top\"")&&glb1.contains("\"Outfit bottoms\""),"top and bottoms keep separate dyed textures");
 GlbMesh mesh;
 check(read_glb_mesh(glb1,mesh)&&!mesh.skipped_primitives,"take 1 reimports through editor GLB reader");
 QFile::remove(root.absoluteFilePath("fighter-r1.glb"));
 { QFile f(root.absoluteFilePath("fighter-r1.glb"));f.open(QIODevice::WriteOnly);f.write(glb1); }
 const auto* rec1=doc.session().assets().find(first);
 const QString path1=rec1?doc.absolute_asset_path(*rec1):QString();
 const auto hash1=sha(read(path1));
 check(hash1==sha(glb1),"take 1 file matches export");
 check(takes_needing_render(doc).empty(),"no stale takes at revision 1");

 // One outfit change through the same widget.
 check(combo("OutfitPattern","check"),"change outfit texture to check");
 check(appearance().value("outfitRevision").toInt()==2,"outfit revision 2");
 auto stale=takes_needing_render(doc);
 check(stale.size()==1&&stale[0]==first,"take 1 listed as needing re-render");
 const auto glb2=take("wide:24,portrait:24",second);
 check(!glb2.isEmpty()&&second&&glb_outfit_revision(glb2)==2,"take 2 stored at revision 2");
 { QFile f(root.absoluteFilePath("fighter-r2.glb"));f.open(QIODevice::WriteOnly|QIODevice::Truncate);f.write(glb2); }
 stale=takes_needing_render(doc);
 check(stale.size()==1&&stale[0]==first,"only take 1 still stale");
 check(sha(read(path1))==hash1,"take 1 bytes unchanged after the outfit change");

 // Undo the take, undo the outfit change: revision 1 is restored.
 const auto withTwo=doc.snapshot();
 doc.undo_stack()->undo();
 check(!doc.session().assets().find(second),"undo removes take 2 record");
 doc.undo_stack()->undo();
 check(appearance().value("outfitRevision").toInt()==1&&outfit_pattern(appearance())=="chevron",
       "undo restores prior outfit revision");
 check(takes_needing_render(doc).empty(),"prior revision: take 1 current again");
 doc.undo_stack()->redo();doc.undo_stack()->redo();
 check(doc.snapshot()==withTwo,"redo restores revision 2 and take 2");

 // Unknown pattern degrades to the plain vertex-colour export.
 {
  auto r=Recipe::from(doc.character(),{{"palette","studio"}});
  r.appearance=appearance();r.appearance["pattern"]="missing-texture";r.shots="wide:2";
  Scene s;
  const bool built=s.build(r);
  const auto g=built?s.glb():QByteArray();
  check(built&&!g.isEmpty()&&!g.contains("image/png")&&s.outfit.empty(),"unknown texture falls back to vertex colour");
  r.appearance.remove("pattern");
  Scene plain;
  check(plain.build(r)&&plain.glb()==g,"fallback is byte-identical to plain export");
 }

 if(!check(doc.save(),"save"))return 5;
 const auto saved=doc.snapshot();
 const auto file=doc.path();
 const auto projectBytes=read(file);
 // Simulated crash during a later save: QSaveFile's temporary is left
 // half-written beside the project; the committed file must still open.
 { QFile partial(file+".ab12Cd");partial.open(QIODevice::WriteOnly);partial.write(projectBytes.left(projectBytes.size()/3)); }
 doc.close();
 check(read(file)==projectBytes,"interrupted save left project file intact");
 check(doc.open(file,false)&&doc.snapshot()==saved,"clean reopen restores revision 2 document");
 QFile::remove(file+".ab12Cd");
 check(outfit_pattern(appearance())=="check"&&takes_needing_render(doc).size()==1,"reopened: pattern and stale list");

 // Missing take file is reported, not treated as current or crashing.
 QFile::rename(path1,path1+".moved");
 std::vector<quint64> missing;
 stale=takes_needing_render(doc,&missing);
 check(missing.size()==1&&missing[0]==first&&stale.empty(),"missing take 1 reported as missing");
 QFile::rename(path1+".moved",path1);
 check(sha(read(path1))==hash1,"take 1 bytes identical at end");
 log<<"take1 sha256 "<<hash1<<"\ntake2 sha256 "<<sha(glb2)<<Qt::endl;
 log<<(failures?"CREATOR TEST FAILED ":"CREATOR TEST PASSED ")<<failures<<Qt::endl;
 return failures?6:0;
}
}
