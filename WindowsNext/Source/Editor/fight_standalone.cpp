// Standalone fighting game: --play-fight <project.mtbx> opens an exported or
// working project's fighters, arena choice and saved fight settings in one
// window (no editor). --play-fight-check <project> <folder> plays it the way
// a player would (keys through the menus, a full bout) and writes a report.
// Controllers: Core SdlGamepads when the build has SDL3 (MTB_ENABLE_SDL3).
#include "editor_document.hpp"
#include "fight_view.hpp"
#include "player_sprite.hpp"
#include "fight_movie.hpp"
#include "fight_arena.hpp"
#include "cinema_project.hpp"
#include <QCryptographicHash>
#include <QJsonObject>
#include <QSaveFile>
#include <cmath>
#include "../Core/sdl_gamepads.hpp"
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QPainter>
#include <QTextStream>
#include <QTimer>
#include <memory>

namespace mtb::editor {
namespace {
bool load(EditorDocument& doc,FightView& view,const QString& project,QString& why){
 if(!doc.open(project,false)){why=doc.last_error();return false;}
 view.set_roster(player::fight_roster(doc));
 view.set_stage_layers(doc.session().stage_config());
 view.apply_settings(doc.state().value("fight").toObject());
 return true;
}
}

int play_fight(const QString& project){
 EditorDocument doc;FightView view;QString why;
 if(!load(doc,view,project,why)){QTextStream(stderr)<<"Cannot open "<<project<<": "<<why<<Qt::endl;return 2;}
 view.setWindowTitle(QObject::tr("MTB Fight - %1").arg(doc.name()));
 view.resize(1280,720);view.show();view.open();
 QObject::connect(&view,&FightView::stop_requested,qApp,&QCoreApplication::quit);
#ifdef MTB_ENABLE_SDL3
 auto pads=std::make_unique<input::SdlGamepads>();
 QTimer poll;
 if(pads->start()){QObject::connect(&poll,&QTimer::timeout,&view,[&]{const auto s=pads->read_all();view.set_pad(1,s[0]);view.set_pad(2,s[1]);});poll.start(8);}
#endif
 return qApp->exec();
}

int play_fight_check(const QString& project,const QString& folder){
 QDir out(folder);if(folder.isEmpty()||!out.mkpath("."))return 1;
 QFile reportFile(out.absoluteFilePath("play-fight-check.txt"));
 if(!reportFile.open(QIODevice::WriteOnly|QIODevice::Truncate))return 1;
 QTextStream log(&reportFile);
 int failures=0;auto check=[&](bool ok,const QString& what){log<<(ok?"PASS ":"FAIL ")<<what<<Qt::endl;failures+=!ok;return ok;};
 EditorDocument doc;FightView view;QString why;
 const bool opened=load(doc,view,project,why); // before the message that reports `why`
 if(!check(opened,"open project "+project+" "+why))return 2;
 view.resize(960,540);view.open();view.stop();
 auto key=[&](int k){for(bool d:{true,false}){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);}};
 auto hold=[&](int k,bool d){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);};
 check(view.screen()==FightView::Screen::Title,"title screen");
 log<<"roster:";for(const auto& f:view.roster())log<<" "<<f.id<<"("<<f.name<<(f.sheet.size()==QSize(1792,768)?", sheet":"")<<")";log<<Qt::endl;
 key(Qt::Key_Return);key(Qt::Key_Return);key(Qt::Key_Return);
 check(view.screen()==FightView::Screen::Bout,QStringLiteral("menus to a bout: %1 vs %2 in %3").arg(view.name(1),view.name(2),view.arena_id()));
 QElapsedTimer clock;clock.start();
 std::vector<double> ms;unsigned steps=0;
 while(!view.finished()&&steps<60000){
  const unsigned ph=steps%80;
  if(ph==0)hold(view.key_for(1,FightView::Right),true);
  if(ph==25){hold(view.key_for(1,FightView::Right),false);hold(view.key_for(1,FightView::Attack),true);}
  if(ph==27)hold(view.key_for(1,FightView::Attack),false);
  if(ph==60)hold(view.key_for(1,FightView::Guard),true);
  if(ph==79)hold(view.key_for(1,FightView::Guard),false);
  QElapsedTimer t;t.start();view.advance();
  if(steps%10==0){QImage img(view.size(),QImage::Format_ARGB32_Premultiplied);view.render(&img);if(steps==600)img.save(out.absoluteFilePath("play-fight.png"));}
  ms.push_back(t.nsecsElapsed()/1e6);
  ++steps;
 }
 const auto total=clock.elapsed();
 check(view.finished(),QStringLiteral("bout finished after %1 steps: wins %2-%3 over %4 rounds").arg(steps).arg(view.bout().wins[0]).arg(view.bout().wins[1]).arg(view.bout().round));
 fighting::BoutState v1,v2;std::vector<std::uint64_t> h1,h2;
 check(fighting::verify_bout(view.replay(),v1,&h1)==-1&&fighting::verify_bout(view.replay(),v2,&h2)==-1&&h1==h2,"replay identical twice");
 std::sort(ms.begin(),ms.end());
 const double p50=ms.empty()?0:ms[ms.size()/2],p99=ms.empty()?0:ms[ms.size()*99/100],worst=ms.empty()?0:ms.back();
 unsigned over=0;for(double v:ms)over+=v>10.0;
 log<<QStringLiteral("step+paint(every 10th) ms: median %1 p99 %2 worst %3; steps over the 10 ms budget %4 of %5; wall %6 ms").arg(p50,0,'f',3).arg(p99,0,'f',3).arg(worst,0,'f',2).arg(over).arg(ms.size()).arg(total)<<Qt::endl;
 log<<(failures?"PLAY FIGHT CHECK FAILED ":"PLAY FIGHT CHECK PASSED ")<<failures<<Qt::endl;
 return failures?3:0;
}

// B5: replay movies from a real bout. Works on `project` in place, so pass a
// disposable copy. Plays a bout by keys, stores its replay, exports movies at
// fractional and whole frame rates, verifies each, re-renders, imports one
// into Movie Studio, reopens the project and exports again.
int fight_movie_check(const QString& project,const QString& folder){
 QDir out(folder);if(folder.isEmpty()||!out.mkpath("."))return 1;
 QFile reportFile(out.absoluteFilePath("fight-movie-check.txt"));
 if(!reportFile.open(QIODevice::WriteOnly|QIODevice::Truncate))return 1;
 QTextStream log(&reportFile);
 int failures=0;auto check=[&](bool ok,const QString& what){log<<(ok?"PASS ":"FAIL ")<<what<<Qt::endl;failures+=!ok;return ok;};
 EditorDocument doc;QString why;
 {
  FightView view;
  const bool opened=load(doc,view,project,why);
  if(!check(opened,"open "+project+" "+why))return 2;
  view.resize(640,360);view.open();view.stop();
  auto key=[&](int k){for(bool d:{true,false}){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);}};
  auto hold=[&](int k,bool d){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);};
  key(Qt::Key_Return);key(Qt::Key_Return);key(Qt::Key_Return);
  unsigned steps=0;
  while(!view.finished()&&steps<60000){
   const unsigned ph=steps%80;
   if(ph==0)hold(view.key_for(1,FightView::Right),true);
   if(ph==25){hold(view.key_for(1,FightView::Right),false);hold(view.key_for(1,FightView::Attack),true);}
   if(ph==27)hold(view.key_for(1,FightView::Attack),false);
   view.advance();++steps;
  }
  if(!check(view.finished(),QStringLiteral("bout played by keys (%1 steps)").arg(steps)))return 3;
  const auto text=QByteArray::fromStdString(fighting::to_text(view.replay()));
  QDir root(doc.folder());root.mkpath("Assets/Replays");
  const QString relative="Assets/Replays/movie-check.mtbreplay";
  QSaveFile f(root.absoluteFilePath(relative));
  check(f.open(QIODevice::WriteOnly)&&f.write(text)==text.size()&&f.commit(),"replay stored");
  doc.apply("Record fight replay",[&]{doc.state()["lastReplay"]=QJsonObject{{"file",relative}};return true;});
  check(doc.save(),"project saved");
 }
 auto loadReplay=[&](fighting::Replay& r){
  QFile f(QDir(doc.folder()).absoluteFilePath(doc.state().value("lastReplay").toObject().value("file").toString()));
  return f.open(QIODevice::ReadOnly)&&fighting::from_text(f.readAll().toStdString(),r);
 };
 fighting::Replay replay;
 if(!check(loadReplay(replay),"replay read back"))return 4;
 const auto before=QByteArray::fromStdString(fighting::to_text(replay));
 struct Rate{int num,den;const char* name;} rates[]={{24000,1001,"23.976"},{30000,1001,"29.97"},{60,1,"60"}};
 std::vector<QByteArray> firstHashes;
 QString firstMovie;
 for(const auto& rate:rates){
  FightView view;view.set_roster(player::fight_roster(doc));
  FightMovieSettings s;s.num=rate.num;s.den=rate.den;
  FightMovieReport rep;
  const auto file=out.absoluteFilePath(QString("fight-%1fps.mp4").arg(rate.name));
  const auto error=export_fight_movie(view,replay,file,s,rep);
  check(error.isEmpty()&&rep.every_frame_decoded&&rep.timestamps_exact&&rep.audio_in_sync&&rep.hits>0&&rep.slow_frames>0,
        QStringLiteral("%1 fps: %2 %3").arg(rate.name,rep.summary(),error));
  if(rate.num==24000){
   firstHashes=rep.frame_hashes;firstMovie=file;
   // Re-render: identical source frames.
   FightView again;again.set_roster(player::fight_roster(doc));FightMovieReport rep2;
   const auto e2=export_fight_movie(again,replay,out.absoluteFilePath("fight-23.976fps-rerender.mp4"),s,rep2);
   check(e2.isEmpty()&&rep2.frame_hashes==rep.frame_hashes,QStringLiteral("re-render gives identical frames (%1)").arg(rep2.frame_hashes.size()));
  }
 }
 // Review corrections (each reproduced before its fix).
 {
  // A two-player replay is labelled as such (not "CPU -1").
  fighting::Replay two=replay;two.cpu[1]=-1;
  FightView v;v.set_roster(player::fight_roster(doc));
  check(v.load_replay(two)&&v.versus()&&v.cpu()==-1,"two-player replay plays back as two players (no CPU label)");
  // An idle drawn bout: no hits, no K.O.: audio check passes, no slow segment.
  fighting::Replay idle;idle.bout=true;idle.rules.round_seconds=1;idle.rules.intro_steps=10;idle.rules.outro_steps=10;idle.rules.max_rounds=3;
  idle.fighter[0]=replay.fighter[0];idle.fighter[1]=replay.fighter[1];idle.arena=replay.arena;
  {fighting::BoutState b;fighting::start_bout(b,idle.config,idle.rules);input::GamepadState z;z.connected=true;while(fighting::record_bout_step(b,idle,{z,z})){}}
  FightView vi;vi.set_roster(player::fight_roster(doc));FightMovieSettings si;FightMovieReport ri;
  const auto ei=export_fight_movie(vi,idle,out.absoluteFilePath("fight-drawn.mp4"),si,ri);
  check(ei.isEmpty()&&ri.hits==0&&ri.slow_frames==0&&ri.audio_in_sync&&ri.every_frame_decoded&&ri.timestamps_exact,"drawn bout without hits: "+ri.summary()+" "+ei);
  // dt = 0.02: the movie lasts as long as the simulated bout.
  fighting::Replay slowdt=idle;slowdt.steps.clear();slowdt.config.dt=0.02;
  {fighting::BoutState b;fighting::start_bout(b,slowdt.config,slowdt.rules);input::GamepadState z;z.connected=true;while(fighting::record_bout_step(b,slowdt,{z,z})){}}
  const double simSeconds=double(slowdt.steps.size())*slowdt.config.dt;
  FightView vd;vd.set_roster(player::fight_roster(doc));FightMovieReport rd;
  const auto ed=export_fight_movie(vd,slowdt,out.absoluteFilePath("fight-dt002.mp4"),si,rd);
  check(ed.isEmpty()&&std::abs(rd.duration-simSeconds)<=double(si.den)/si.num,QStringLiteral("dt 0.02: movie %1 s for %2 s simulated").arg(rd.duration).arg(simSeconds));
 }
 // Movie Studio: import the 23.976 fps replay movie as a take.
 auto countTakes=[&]{int n=0;for(const auto& a:doc.session().assets().records())n+=QString::fromStdString(a.relative_source).startsWith("Assets/Cinema/");return n;};
 const int takesBefore=countTakes();
 const auto imported=cinema::import_movie(doc,firstMovie);
 check(imported.isEmpty()&&countTakes()==takesBefore+1,QStringLiteral("import adds one Movie Studio take (%1 -> %2)").arg(takesBefore).arg(countTakes()));
 check(imported.isEmpty(),"imported into Movie Studio "+imported);
 check(doc.save(),"saved with the take");
 const auto path=doc.path();doc.close();
 check(doc.open(path,false),"reopened");
 fighting::Replay reopened;
 check(loadReplay(reopened)&&QByteArray::fromStdString(fighting::to_text(reopened))==before,"replay unchanged after export and reopen");
 {
  FightView view;view.set_roster(player::fight_roster(doc));FightMovieSettings s;FightMovieReport rep;
  const auto e=export_fight_movie(view,reopened,out.absoluteFilePath("fight-23.976fps-reopened.mp4"),s,rep);
  check(e.isEmpty()&&rep.frame_hashes==firstHashes,"after reopen: same frames as the first export");
 }
 int takes=0;for(const auto& a:doc.session().assets().records())takes+=QString::fromStdString(a.relative_source).startsWith("Assets/Cinema/");
 check(takes>=1,QStringLiteral("Movie Studio takes after reopen: %1").arg(takes));
 log<<(failures?"FIGHT MOVIE CHECK FAILED ":"FIGHT MOVIE CHECK PASSED ")<<failures<<Qt::endl;
 return failures?5:0;
}

// --fight-bench <project> <folder> [WxH]: paint cost of a bout at a target
// resolution (default 3840x2160) against the 120 Hz budget (8.33 ms).
int fight_bench(const QString& project,const QString& folder,const QString& size,const QString& arenaId){
 QDir out(folder);if(folder.isEmpty()||!out.mkpath("."))return 1;
 const QString tag=arenaId.isEmpty()?QStringLiteral("default"):arenaId;
 QFile reportFile(out.absoluteFilePath("fight-bench.txt"));
 if(!reportFile.open(QIODevice::WriteOnly|QIODevice::Append))return 1;
 QTextStream log(&reportFile);
 EditorDocument doc;FightView view;QString why;
 const bool opened=load(doc,view,project,why);
 if(!opened){log<<"FAIL open "<<why<<Qt::endl;return 2;}
 if(!arenaId.isEmpty()){view.apply_settings(QJsonObject{{"arena",arenaId}});if(view.arena_id()!=arenaId){log<<"FAIL arena "<<arenaId<<" not available"<<Qt::endl;return 3;}}
 const auto parts=size.split('x');
 const QSize target(parts.value(0).toInt()>0?parts.value(0).toInt():3840,parts.value(1).toInt()>0?parts.value(1).toInt():2160);
 view.resize(target);view.open();view.stop();
 auto key=[&](int k){for(bool d:{true,false}){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);}};
 key(Qt::Key_Return);key(Qt::Key_Return);key(Qt::Key_Return);
 QImage frame(target,QImage::Format_ARGB32_Premultiplied);
 std::vector<double> paint,total;
 // One presented frame = the simulation steps due (100 Hz sim, 120 Hz frames:
 // 0 or 1 step) plus drawing. Drawing is also reported on its own.
 double due=0;
 for(int i=0;i<1440&&!view.finished();++i){
  QElapsedTimer all;all.start();
  due+=100.0/120.0;while(due>=1){view.advance();due-=1;}
  QElapsedTimer t;t.start();{QPainter p(&frame);view.render(&p);}
  paint.push_back(t.nsecsElapsed()/1e6);total.push_back(all.nsecsElapsed()/1e6);
  if(i==720)frame.save(out.absoluteFilePath(QStringLiteral("fight-bench-%1-%2x%3.png").arg(tag).arg(target.width()).arg(target.height())));
 }
 const double budget=1000.0/120;
 auto line=[&](std::vector<double> v,const char* what){
  std::sort(v.begin(),v.end());unsigned over=0;for(double x:v)over+=x>budget;
  return QStringLiteral("%1 median %2 ms, p95 %3, p99 %4, worst %5; %6 of %7 over %8 ms")
   .arg(what).arg(v[v.size()/2],0,'f',2).arg(v[v.size()*95/100],0,'f',2).arg(v[v.size()*99/100],0,'f',2).arg(v.back(),0,'f',2).arg(over).arg(v.size()).arg(budget,0,'f',2);
 };
 log<<QStringLiteral("%1x%2 arena %3 (software QPainter, %4 stage layers): ").arg(target.width()).arg(target.height()).arg(tag).arg(view.stage_layer_count())
    <<line(paint,"draw")<<" | "<<line(total,"frame")<<Qt::endl;
 return 0;
}
}

namespace mtb::editor {
namespace {
double luminance(QRgb c){
 auto lin=[](int v){const double x=v/255.0;return x<=0.04045?x/12.92:std::pow((x+0.055)/1.055,2.4);};
 return 0.2126*lin(qRed(c))+0.7152*lin(qGreen(c))+0.0722*lin(qBlue(c));
}
QByteArray file_hash(const QString& f){QFile in(f);if(!in.open(QIODevice::ReadOnly))return {};return QCryptographicHash::hash(in.readAll(),QCryptographicHash::Sha256).toHex();}
}

int arena_check(const QString& project,const QString& folder){
 QDir out(folder);if(folder.isEmpty()||!out.mkpath("."))return 1;
 QFile reportFile(out.absoluteFilePath("arena-check.txt"));
 if(!reportFile.open(QIODevice::WriteOnly|QIODevice::Truncate))return 1;
 QTextStream log(&reportFile);int failures=0;
 auto check=[&](bool ok,const QString& what){log<<(ok?"PASS ":"FAIL ")<<what<<Qt::endl;if(!ok)++failures;return ok;};
 stage::StageConfig made;std::vector<QByteArray> hashes;
 QString folderRel;
 {
  EditorDocument doc;
  if(!check(doc.open(project,false),"open "+project))return 2;
  QDir root(doc.folder());folderRel="Assets/Arenas/ember-gorge";
  for(int n=2;root.exists(folderRel);++n)folderRel=QStringLiteral("Assets/Arenas/ember-gorge-%1").arg(n);
  QString error;QElapsedTimer t;t.start();
  // Timed before the message is built (argument order is unspecified).
  const bool generated=arena::generate(root.absoluteFilePath(folderRel),made,error);const qint64 ms=t.elapsed();
  if(!check(generated,QStringLiteral("generated 64 layers in %1 ms %2").arg(ms).arg(error)))return 3;
  qint64 bytes=0;for(const auto& l:made.layers){const auto f=QString::fromStdWString(l.path);hashes.push_back(file_hash(f));bytes+=QFileInfo(f).size();}
  log<<"     layer files: "<<bytes/1024<<" KiB on disk"<<Qt::endl;
  const auto before=doc.session().stage_config();
  check(doc.apply("Generate 64-layer arena",[&]{auto c=doc.session().stage_config();c.layers=made.layers;return doc.session().update_stage_config(c);}),"applied to the stage as one step");
  check(doc.save(),"project saved");
  (void)before;
 }
 {
  EditorDocument doc;
  check(doc.open(project,false),"reopened");
  const auto& got=doc.session().stage_config().layers;int same=0,files=0,filled=0;
  for(std::size_t i=0;i<64;++i){
   const auto& a=got[i];const auto& b=made.layers[i];
   filled+=!a.path.empty();
   same+=a.path==b.path&&a.depth==b.depth&&a.x==b.x&&a.y==b.y&&a.visible==b.visible;
   files+=file_hash(QString::fromStdWString(a.path))==hashes[i];
  }
  check(filled==64&&same==64&&files==64,QStringLiteral("after reopen: %1 of 64 slots filled, %2 settings identical, %3 image files unchanged").arg(filled).arg(same).arg(files));
  // The fight view with those layers.
  FightView view;view.set_roster(player::fight_roster(doc));
  const int loaded=view.set_stage_layers(doc.session().stage_config());
  check(loaded==64,QStringLiteral("fight view loaded %1 layers").arg(loaded));
  view.apply_settings(QJsonObject{{"arena","stage"}});
  check(view.arena_id()=="stage","arena 'stage' selectable");
  // Edge coverage at and between the camera limits, 1080p and 4K.
  for(QSize size:{QSize(1920,1080),QSize(3840,2160)}){
   int worst=0;double at=0;
   for(double c:{-arena::camera_limit,-arena::camera_limit/2,0.0,arena::camera_limit/2,arena::camera_limit,-arena::camera_limit-1e-9}){
    const QImage img=view.stage_image(size,c);int gaps=0;
    for(int y=0;y<img.height();y+=1){const QRgb* row=reinterpret_cast<const QRgb*>(img.constScanLine(y));for(int x=0;x<img.width();++x)gaps+=qAlpha(row[x])<255;}
    if(gaps>worst){worst=gaps;at=c;}
    if(c==arena::camera_limit&&size.width()==3840)img.save(out.absoluteFilePath("arena-4k-camera-right.png"));
   }
   check(worst==0,QStringLiteral("%1x%2: no uncovered pixels at camera -480, -240, 0, 240, 480%3").arg(size.width()).arg(size.height()).arg(worst?QStringLiteral(" (%1 at %2)").arg(worst).arg(at):QString()));
  }
  { // The fast path (culling + tiles) against drawing every layer whole.
   int differ=0;QString where;
   for(double c:{-arena::camera_limit,-317.3,-0.5,0.0,123.4,arena::camera_limit}){
    const QImage a=view.stage_image(QSize(1920,1080),c),b=view.stage_reference(c);
    if(a!=b){++differ;where+=QStringLiteral(" %1").arg(c);}
   }
   check(differ==0,QStringLiteral("culled, tiled drawing identical to drawing all 64 layers at 6 camera positions%1").arg(differ?" (differs at"+where+")":QString()));
  }
  check(arena::camera_for(-1000)==-arena::camera_limit&&arena::camera_for(5000)==arena::camera_limit&&arena::camera_for(320)==0,"camera clamps at +/-480 and centres at the stage middle");
  // A bout by keys at 4K: camera stays in limits, then fighter contrast.
  const QSize k4(3840,2160);view.resize(k4);view.open();view.stop();
  auto key=[&](int k){for(bool d:{true,false}){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);}};
  key(Qt::Key_Return);key(Qt::Key_Return);key(Qt::Key_Return);
  double lo=1e9,hi=-1e9;
  for(int i=0;i<600&&!view.finished();++i){view.advance();lo=std::min(lo,view.camera_x());hi=std::max(hi,view.camera_x());}
  check(lo>=-arena::camera_limit&&hi<=arena::camera_limit,QStringLiteral("camera during 600 steps of play: %1 to %2").arg(lo,0,'f',1).arg(hi,0,'f',1));
  QImage frame(k4,QImage::Format_ARGB32_Premultiplied);{QPainter p(&frame);view.render(&p);}
  frame.save(out.absoluteFilePath("arena-4k.png"));
  const QImage bg=view.stage_image(k4,view.camera_x());bg.save(out.absoluteFilePath("arena-4k-stage-only.png"));
  // Fighter pixels = where the frame differs from the bare stage, inside the
  // play band (below the HUD, above the floor line).
  std::vector<double> ratios;
  for(int y=int(k4.height()*0.22);y<int(k4.height()*arena::floor_y/arena::logical_height);++y)for(int x=0;x<k4.width();x+=2){
   const QRgb f=frame.pixel(x,y),b=bg.pixel(x,y);
   if(std::abs(qRed(f)-qRed(b))+std::abs(qGreen(f)-qGreen(b))+std::abs(qBlue(f)-qBlue(b))<24)continue;
   const double lf=luminance(f),lb=luminance(b);ratios.push_back((std::max(lf,lb)+0.05)/(std::min(lf,lb)+0.05));
  }
  std::sort(ratios.begin(),ratios.end());
  const double median=ratios.empty()?0:ratios[ratios.size()/2];
  std::size_t above=0;for(double r:ratios)above+=r>=3;
  log<<QStringLiteral("     every fighter pixel vs the arena behind it: %1 pixels, median %2:1, %3% at 3:1 or more (information)")
   .arg(ratios.size()).arg(median,0,'f',2).arg(ratios.empty()?0:100.0*above/ratios.size(),0,'f',1)<<Qt::endl;
  // Silhouette readability: the fighters drawn alone give the real outline;
  // 2 px inside it (the rim on this arena) against the arena 3 px outside.
  view.set_arena_hidden(true);
  QImage alone(k4,QImage::Format_ARGB32_Premultiplied);alone.fill(Qt::transparent);{QPainter p(&alone);view.render(&p,QPoint(),QRegion(),QWidget::DrawChildren);} // no window background
  view.set_arena_hidden(false);
  auto inside=[&](int x,int y){return qAlpha(alone.pixel(x,y))>=128;};
  std::vector<double> edge;
  const int y0=int(k4.height()*0.22),y1=int(k4.height()*arena::floor_y/arena::logical_height)-4;
  for(int y=y0;y<y1;y+=2)for(int x=1;x<k4.width()-1;++x){
   if(inside(x,y)==inside(x-1,y))continue;
   const int dir=inside(x,y)?1:-1,edgeIn=inside(x,y)?x:x-1,edgeOut=inside(x,y)?x-1:x;
   const int in=std::clamp(edgeIn+2*dir,0,k4.width()-1),outside=std::clamp(edgeOut-3*dir,0,k4.width()-1);
   if(!inside(in,y)||inside(outside,y))continue; // a gap too thin to measure
   const double lf=luminance(frame.pixel(in,y)),lb=luminance(frame.pixel(outside,y));
   edge.push_back((std::max(lf,lb)+0.05)/(std::min(lf,lb)+0.05));
  }
  std::sort(edge.begin(),edge.end());
  std::size_t edgeAbove=0;for(double r:edge)edgeAbove+=r>=3;
  const double share=edge.empty()?0:100.0*edgeAbove/edge.size();
  check(!edge.empty()&&share>=90,QStringLiteral("fighter outline readability: %1 outline points, median %2:1, %3% at 3:1 or more (needs 90%)")
   .arg(edge.size()).arg(edge.empty()?0:edge[edge.size()/2],0,'f',2).arg(share,0,'f',1));
 }
 log<<(failures?"ARENA CHECK FAILED ":"ARENA CHECK PASSED ")<<failures<<Qt::endl;
 return failures?4:0;
}
}
