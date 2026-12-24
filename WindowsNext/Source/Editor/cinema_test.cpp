// Exercises the same dialog, GL driver, worker, H.264 encoder and project
// transactions as the editor. Run --cinema-test in a fresh output folder.
#include "cinema_dialog.hpp"
#include "cinema_renderer.hpp"
#include "cinema_materials.hpp"
#include "cinema_project.hpp"
#include "editor_document.hpp"
#include "glb_mesh.hpp"
#include "workspaces.hpp"
#include "editor_views.hpp"
#include "movie_picture.hpp"
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QLabel>
#include <QElapsedTimer>
#include <QThread>
#include <QSysInfo>
#include <QProgressBar>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QTextStream>
#include <QTimer>

namespace mtb::editor::cinema {
namespace {
QImage wait_picture(QLabel* picture){
 QElapsedTimer elapsed;elapsed.start();
 while(picture->pixmap().isNull()&&elapsed.elapsed()<15000){
  QApplication::processEvents(QEventLoop::AllEvents,20);QThread::msleep(5);
 }
 return picture->pixmap().toImage();
}
}

// The portable and installed copies run this without a hardware GL context.
// The 1 s fixture has a red upper half until 500 ms, then a green one.
bool smoke(QString& report){
 if(!test_encoder_recovery(report))return false;
 const QImage player(":/editor/ember.png"),backdrop(":/editor/basin.jpg");
 const QImage faceSheet(":/editor/ember-face.png");
 if(faceSheet.size()!=player.size()||!faceSheet.hasAlphaChannel()||faceSheet==player||
    player.size()!=QSize(7*256,3*256)||!player.hasAlphaChannel()||backdrop.size()!=QSize(1920,1080)){
  report+="Stage: missing or invalid baked art\n";
  return false;
 }
 QTemporaryDir dir;
 if(!dir.isValid())return false;
 EditorDocument doc;
 NewProjectSpec spec;
 spec.name="Cinema smoke";spec.parent_folder=dir.path();spec.framework=Framework::Movie;
 if(!doc.create(spec))return false;
 auto recipe=Recipe::from(doc.character(),{});
 recipe.shots="wide:12,portrait:12";recipe.gait=1;
 Scene scene;
 if(!scene.build(recipe))return false;
 const auto path=dir.filePath("fixture.mp4");
 if(!QFile::copy(":/editor/timeline_colors.mp4",path))return false;
 const auto before=doc.snapshot();
 quint64 model_id=0;
 const auto error=insert_take(doc,scene.recipe,scene.glb(),path,&model_id);
 if(!error.isEmpty()){report+=error+"\n";return false;}
 const auto* record=doc.session().assets().find(model_id);
 GlbMesh mesh;
 if(!record||!read_glb_mesh_file(doc.absolute_asset_path(*record),mesh)||mesh.triangles()<10000)return false;
 if(mesh.primitives!=int(Finish::Skin)||mesh.skipped_primitives||
    mesh.triangles()!=scene.indices.size()/3||mesh.positions.size()!=scene.vertices.size()){
  report+="Cinema: material split lost or duplicated geometry\n";
  return false;
 }
 auto openFace=recipe;
 openFace.shots="portrait:48";
 openFace.portrait=true;
 Scene portrait;
 GlbMesh human;
 if(!Recipe::from(doc.character(),openFace.settings()).portrait||!portrait.build(openFace))return false;
 const auto glb=portrait.glb();
 if(portrait.blink(36)!=1.f||portrait.blink(40)!=0.f||!glb.contains("targets"))return false;
 if(!glb.contains("CC BY 3.0")||!glb.contains("normalTexture")||!glb.contains("TANGENT")||
    !read_glb_mesh(glb,human)||human.skipped_primitives||human.triangles()!=portrait.indices.size()/3){
  report+="Cinema: open-face GLB materials or geometry missing\n";
  return false;
 }
 // Switching to a custom character must clear any stale explorer face
 // setting and preserve the Studio rig's secondary joint weights.
 auto custom=openFace;
 custom.palette=int(palettes.indexOf("studio"));
 Scene studio;
 if(!studio.build(custom)||studio.recipe.portrait||!studio.blinkOffsets.empty())return false;
 bool blended=false;
 for(const auto& v:studio.vertices)blended|=v.blend>0&&v.secondary!=v.joint;
 const auto studioGlb=studio.glb();
 GlbMesh customMesh;
 if(!blended||studioGlb.contains("CC BY 3.0")||!read_glb_mesh(studioGlb,customMesh)||
    customMesh.triangles()!=studio.indices.size()/3)return false;
 const auto after=doc.snapshot();
 doc.undo_stack()->undo();
 if(doc.snapshot()!=before)return false;
 doc.undo_stack()->redo();
 if(doc.snapshot()!=after||!doc.save())return false;
 const auto file=doc.path();
 doc.close();
 if(!doc.open(file,false)||doc.snapshot()!=after)return false;
 report+="Cinema: native rig, animated GLB, two clips, undo, redo and reopen passed\n";
#ifndef _WIN32
 if(QStandardPaths::findExecutable("ffmpeg").isEmpty()){
  report+="Cinema: skipped movie decode (FFmpeg unavailable)\n";return true;
 }
#endif
 MoviePicture picture(nullptr);
 picture.resize(400,240);
 for(quint64 t:{100,750,200}){
  picture.position(doc,t,true);
  const auto image=wait_picture(&picture);
  if(image.isNull()){report+="Cinema: "+picture.text()+"\n";return false;}
  const auto color=image.pixelColor(image.width()/2,image.height()/4);
  const bool red=color.red()>150&&color.green()<100;
  const bool green=color.green()>150&&color.red()<100;
  if(t<500?!red:!green){report+=QString("Cinema: unexpected %1 at %2 ms\n").arg(color.name()).arg(t);return false;}
 }
 report+="Cinema: video seek red / green / red passed\n";
 return true;
}

int test(const QString& output,int quality,bool require_gpu){
 // The 8K smoke clip covers all three angles in one second.
 const bool production=quality>=2&&quality<=4;
 QDir root(output);
 if(output.isEmpty()||!root.mkpath("."))return 1;
 QFile report(root.absoluteFilePath("cinema-test.txt"));
 if(!report.open(QIODevice::WriteOnly|QIODevice::NewOnly))return 2;
 QTextStream log(&report);
 log<<QSysInfo::prettyProductName()<<" / "<<QApplication::platformName()<<Qt::endl;
 #define VERIFY(expr) do{if(!(expr)){log<<"FAIL "<<#expr<<Qt::endl;return 3;}log<<"PASS "<<#expr<<Qt::endl;}while(false)
 EditorDocument doc;
 NewProjectSpec spec;
 spec.name="Cinema";spec.parent_folder=root.absolutePath();spec.framework=Framework::Movie;
 VERIFY(doc.create(spec));
 VERIFY(doc.character().set_name(L"Ember"));
 VERIFY(doc.character().set_body(character::Body::Height,1.85));
 // Exercise the studio mesh on the installed editor, including the actual
 // animated GLB and decoded timeline. The smoke fixture still tests the suit.
 VERIFY(doc.character().wear(character::Slot::Hair,L"Ponytail",character::Material::Hair));
 VERIFY(doc.character().set_morph(character::Morph::Smile,.8));
 auto r=Recipe::from(doc.character(),{{"palette","studio"}});
 VERIFY(r.name=="Ember"&&r.height==1.85);
 r.shots="wide:0";VERIFY(!r.validate());
 r.shots="track:720,reveal:2";VERIFY(!r.validate());
 if(production){
  r.shots="wide:72,portrait:48,reveal:96";r.quality=quality;r.gait=3;
 }else{
  r.shots="wide:7,portrait:9,reveal:8";r.quality=quality;r.gait=2;
 }
 const quint64 duration_ms=production?9000:1000;
 const quint64 portrait_ms=production?3000:292;
 const quint64 reveal_ms=production?5000:667;
 VERIFY(r.validate());
 VERIFY(Recipe::from(doc.character(),r.settings()).quality==quality);
 log<<"Resolution "<<r.size().width()<<" x "<<r.size().height()<<Qt::endl;
 doc.apply("Set shots",[&]{doc.state()["cinema"]=r.settings();return true;});
 const auto before=doc.snapshot();
 QElapsedTimer elapsed;
 elapsed.start();
 QTimer monitor;
 bool started=false,timed_out=false;
 int last_frame=-1;
 QObject::connect(&monitor,&QTimer::timeout,[&]{
  auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
  if(!dialog)return;
  auto* render=dialog->findChild<QPushButton*>("RenderFilm");
  auto* progress=dialog->findChild<QProgressBar*>();
  if(!started){
   if(auto* slider=dialog->findChild<QSlider*>())slider->setValue(production?91:10);
   if(auto* preview=dialog->findChild<QLabel*>("CinemaPreview"))
    log<<"Renderer "<<preview->toolTip()<<Qt::endl;
   dialog->grab().save(root.absoluteFilePath("cinema.png"));
   // The dialog initializes the preview synchronously. A disabled button
   // here means setup failed, not that a render is in progress.
   if(render&&render->isEnabled()){
    started=true;
    render->click();
   }
  }
  if(!started||!render||render->isEnabled()){
   // Success accepts the dialog. If it stays open, surface the real error.
   for(auto* label:dialog->findChildren<QLabel*>())
    if(!label->text().isEmpty())log<<label->text()<<Qt::endl;
   dialog->reject();
  }else if(!timed_out&&elapsed.elapsed()>(quality>=2?1200000:90000)){
   timed_out=true;
   log<<"Render timed out"<<Qt::endl;
   dialog->reject();
  }else if(progress&&progress->value()/24!=last_frame){
   last_frame=progress->value()/24;
   log<<"Frame "<<progress->value()<<" / "<<progress->maximum()<<Qt::endl;
  }
 });
 monitor.start(200);
 RenderInfo info;
 const auto id=edit(doc,nullptr,&info);
 monitor.stop();
 log<<"Render dialog elapsed "<<elapsed.elapsed()<<" ms"<<Qt::endl;
 VERIFY(!timed_out);
 log<<"Film renderer "<<info.driver<<Qt::endl;
 log<<"Encoder "<<info.codec<<Qt::endl;
 if(!info.fallback.isEmpty())log<<"Encoder fallback "<<info.fallback<<Qt::endl;
 VERIFY(id!=0);
 if(require_gpu)VERIFY(info.hardware());
 VERIFY(doc.session().assets().records().size()==2);
 const auto* model=doc.session().assets().find(id);
 GlbMesh mesh;
 VERIFY(model&&read_glb_mesh_file(doc.absolute_asset_path(*model),mesh)&&mesh.triangles()>10000);
 const auto clips=doc.session().media_timeline().clips();
 VERIFY(clips.size()==3&&clips.front().start_ms==0&&clips.back().end_ms()==duration_ms);
 VERIFY(clips[0].end_ms()==clips[1].start_ms&&clips[1].end_ms()==clips[2].start_ms);
 VERIFY(clips[1].source_in_ms==portrait_ms&&clips[2].source_in_ms==reveal_ms);
 const auto* video=doc.session().assets().find(clips.front().asset_id);
 VERIFY(video&&video->kind==sim_make::AssetKind::Video);
 const auto film=doc.absolute_asset_path(*video);
 const auto after=doc.snapshot();
 doc.undo_stack()->undo();VERIFY(doc.snapshot()==before);
 doc.undo_stack()->redo();VERIFY(doc.snapshot()==after);
 VERIFY(!insert_take(doc,r,"invalid glb",film).isEmpty());
 VERIFY(doc.snapshot()==after);
 VERIFY(doc.save());
 const auto project=doc.path();
 doc.close();
 VERIFY(doc.open(project,false)&&doc.snapshot()==after);
 {
  std::unique_ptr<Workspace> movie(create_workspace(Studio::Movie,&doc,nullptr));
  movie->resize(1280,720);movie->show();movie->refresh();
  auto* picture=movie->findChild<QLabel*>("CinemaPicture");
  auto* timeline=movie->findChild<TimelineView*>();
  VERIFY(picture&&timeline);
  auto seek=[&](double t){
   timeline->set_playhead(t);Q_EMIT timeline->playhead_moved(t);
   return wait_picture(picture);
  };
  const auto first=seek(0);
  const auto second=seek(production?4.0:.4);
  VERIFY(!first.isNull()&&!second.isNull()&&first!=second);
  log<<"Timeline picture "<<second.width()<<" x "<<second.height()<<Qt::endl;
  // Allow one pixel for Qt scaling. A 1088-row H.264 storage buffer
  // displayed without its crop would leave a green band below this shot.
  VERIFY(std::abs(second.width()*9-second.height()*16)<=16);
  const auto bottom=second.pixelColor(second.width()/4,second.height()-1);
  log<<"Portrait lower edge "<<bottom.name()<<Qt::endl;
  VERIFY(bottom.red()>bottom.green());
  VERIFY(movie->grab().save(root.absoluteFilePath("timeline.png")));
  VERIFY(seek(0)==first);
  const double end=double(duration_ms)/1000;
  timeline->set_playhead(end);Q_EMIT timeline->playhead_moved(end);
  VERIFY(picture->isHidden());
 }
 VERIFY(import_movie(doc,film).isEmpty());
 VERIFY(doc.session().media_timeline().clips().back().start_ms==duration_ms);
 doc.undo_stack()->undo();
 QString package;
 VERIFY(doc.export_package(&package));
 VERIFY(QFileInfo::exists(QDir(package).filePath(QDir(doc.folder()).relativeFilePath(film))));
 log<<"RESULT PASS"<<Qt::endl;
 return 0;
 #undef VERIFY
}
}
