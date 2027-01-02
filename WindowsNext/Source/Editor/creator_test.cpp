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
#include "player_sprite.hpp"
#include <QJsonDocument>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QTextStream>
#include <QUndoStack>
#include <algorithm>
#include <cstring>
#include <numbers>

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
 {// Tartan: offered in the panel, tiles seamlessly (symmetric 128 px sett,
  // 2/2 twill), and differs from Check; selecting it is undoable.
  auto o=doc.state().value("appearance").toObject();o["pattern"]="tartan";
  const QImage t=outfit_texture(doc.character(),o,2);
  bool tiles=!t.isNull()&&t.width()==256&&t.height()==256;
  for(int y=0;tiles&&y<256;++y)for(int x=0;x<256;++x)
   if(t.pixel(x,y)!=t.pixel((x+128)%256,y)||t.pixel(x,y)!=t.pixel(x,(y+128)%256)){tiles=false;break;} // each axis on its own (review fix)
  QSet<QRgb> colours;for(int y=0;y<256;++y)for(int x=0;x<256;++x)colours.insert(t.pixel(x,y)&0xFFFFFF);
  o["pattern"]="check";
  check(tiles&&colours.size()>=5&&t!=outfit_texture(doc.character(),o,2),"Character Studio: tartan texture tiles and is its own pattern");
  check(combo("OutfitPattern","tartan")&&outfit_pattern(doc.state().value("appearance").toObject())=="tartan","Character Studio: tartan selectable");
  doc.undo_stack()->undo();
 }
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

 // Review corrections (each reproduced before its fix):
 // (a) matching dyes must not texture skin, trim or shoes.
 {
  auto tagged=[&](QJsonObject o){
   auto r=Recipe::from(doc.character(),{{"palette","studio"}});
   r.appearance=o;r.shots="wide:2";
   Scene sc;if(!sc.build(r))return -1;
   int n=0;for(auto t:sc.outfit)n+=t!=0;return n;
  };
  auto o=appearance();
  const int distinct=tagged(o);
  auto same=o;same["top"]=style::color(doc.character(),o,style::skin).name();
  same["trim"]=same["top"];same["shoe"]=o.value("bottom");
  check(distinct>0&&tagged(same)==distinct,"outfit tagging independent of matching skin/trim/shoe dyes");
 }
 // (b) a fresh plain take after outfit edits is current, and suit takes are ignored.
 {
  quint64 plain=0,suit=0;
  check(combo("OutfitPattern","none"),"outfit texture back to plain");
  take("wide:2",plain);
  auto s2=takes_needing_render(doc);
  check(plain&&std::find(s2.begin(),s2.end(),plain)==s2.end(),"fresh plain take is not stale");
  auto r=Recipe::from(doc.character(),{{"palette","ember"},{"shots","wide:2"}});
  Scene sc;
  check(sc.build(r)&&insert_take(doc,sc.recipe,sc.glb(),{},&suit).isEmpty(),"suit take stored");
  s2=takes_needing_render(doc);
  check(std::find(s2.begin(),s2.end(),suit)==s2.end(),"suit take not judged by outfit");
  doc.undo_stack()->undo();doc.undo_stack()->undo();doc.undo_stack()->undo();
  check(outfit_pattern(appearance())=="check"&&doc.snapshot()==withTwo,"undo back to revision 2 state");
 }
 // (c) a dye change that alters the texture marks takes stale.
 {
  const auto keep=doc.snapshot();
  doc.apply("Top dye",[&]{auto o=appearance();o["top"]="#1F5E8E";doc.state()["appearance"]=o;return true;});
  auto s2=takes_needing_render(doc);
  check(std::find(s2.begin(),s2.end(),second)!=s2.end(),"dye change marks textured take stale");
  doc.undo_stack()->undo();
  check(doc.snapshot()==keep,"dye change undone");
 }
 // (d) a corrupt take file is unreadable, not stale.
 {
  const auto* r2=doc.session().assets().find(second);
  const auto p2=r2?doc.absolute_asset_path(*r2):QString();
  const auto keep=read(p2);
  { QFile f(p2);f.open(QIODevice::WriteOnly|QIODevice::Truncate);f.write("garbage"); }
  std::vector<quint64> bad;
  auto s2=takes_needing_render(doc,&bad);
  check(std::find(bad.begin(),bad.end(),second)!=bad.end()&&std::find(s2.begin(),s2.end(),second)==s2.end(),
        "corrupt take reported unreadable");
  // Truncated after the JSON chunk (no binary data) is unreadable too.
  { QFile f(p2);f.open(QIODevice::WriteOnly|QIODevice::Truncate);
    quint32 j=0;std::memcpy(&j,keep.constData()+12,4);f.write(keep.left(20+j)); }
  bad.clear();s2=takes_needing_render(doc,&bad);
  check(std::find(bad.begin(),bad.end(),second)!=bad.end(),"take truncated after JSON reported unreadable");
  { QFile f(p2);f.open(QIODevice::WriteOnly|QIODevice::Truncate);f.write(keep); }
 }
 // B2 review F1: no outfit triangle may interpolate across the texture
 // wrap in the renderer (it smeared two repeats into one triangle).
 {
  auto r=Recipe::from(doc.character(),{{"palette","studio"}});
  r.appearance=appearance();r.appearance["pattern"]="chevron";r.shots="wide:2";
  Scene sc;
  int across=0,total=0,seam=0,poles=0;
  if(sc.build(r))for(std::size_t i=0;i<sc.indices.size();i+=3){
   if(sc.vertices[sc.indices[i]].cloth.w()<.5f)continue;
   ++total;
   // A seam triangle is narrow the short way round but spans > half a turn
   // in raw u. The renderer must receive it as unit directions (the shader
   // then derives u per fragment), never as raw u. Wide pole triangles are
   // the known cap/pole distortion and are only counted.
   float shortWay=0,lo=9,hi=-9;bool unit=true;
   for(int k=0;k<3;++k){
    const auto& p=sc.vertices[sc.indices[i+k]].cloth;const auto& q=sc.vertices[sc.indices[i+(k+1)%3]].cloth;
    const float dot=std::clamp(p.x()*q.x()+p.y()*q.y(),-1.f,1.f);
    shortWay=std::max(shortWay,std::acos(dot)/(2*std::numbers::pi_v<float>));
    const float u=std::atan2(p.x(),p.y())/(2*std::numbers::pi_v<float>)+.5f;lo=std::min(lo,u);hi=std::max(hi,u);
    unit&=std::abs(p.x()*p.x()+p.y()*p.y()-1)<1e-3f;
   }
   if(shortWay>.25f){++poles;continue;}
   if(hi-lo>.5f){++seam;across+=!unit;}
  }
  log<<"     outfit triangles "<<total<<", seam "<<seam<<" (raw-u "<<across<<"), pole/cap "<<poles<<Qt::endl;
  check(total>0&&seam>0&&across==0,"renderer outfit UVs unwrap at the seam");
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
 // Standalone fighting game: Kestrel as the player (when this platform can
 // bake her), then export. The exported folder must carry the sheet.
 {
  const bool baked=player::select_character(doc).isEmpty();
  QString exported;
  const bool ok=doc.export_package(&exported);
  const auto manifest=QJsonDocument::fromJson(read(QDir(exported).absoluteFilePath("manifest.json"))).object();
  check(ok&&(!baked||manifest.value("fight_files").toInt()>=1),baked?"export carries the Stage player sheet":"export (no OpenGL: player sheet not baked)");
  log<<"exported "<<exported<<(baked?" with Kestrel":" without a baked player")<<Qt::endl;
 }
 log<<"take1 sha256 "<<hash1<<"\ntake2 sha256 "<<sha(glb2)<<Qt::endl;
 log<<(failures?"CREATOR TEST FAILED ":"CREATOR TEST PASSED ")<<failures<<Qt::endl;
 return failures?6:0;
}
}
