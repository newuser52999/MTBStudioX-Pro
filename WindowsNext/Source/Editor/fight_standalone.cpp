// Standalone fighting game: --play-fight <project.mtbx> opens an exported or
// working project's fighters, arena choice and saved fight settings in one
// window (no editor). --play-fight-check <project> <folder> plays it the way
// a player would (keys through the menus, a full bout) and writes a report.
// Controllers: Core SdlGamepads when the build has SDL3 (MTB_ENABLE_SDL3).
#include "editor_document.hpp"
#include "fight_view.hpp"
#include "player_sprite.hpp"
#include "fight_movie.hpp"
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
int fight_bench(const QString& project,const QString& folder,const QString& size){
 QDir out(folder);if(folder.isEmpty()||!out.mkpath("."))return 1;
 QFile reportFile(out.absoluteFilePath("fight-bench.txt"));
 if(!reportFile.open(QIODevice::WriteOnly|QIODevice::Truncate))return 1;
 QTextStream log(&reportFile);
 EditorDocument doc;FightView view;QString why;
 const bool opened=load(doc,view,project,why);
 if(!opened){log<<"FAIL open "<<why<<Qt::endl;return 2;}
 const auto parts=size.split('x');
 const QSize target(parts.value(0).toInt()>0?parts.value(0).toInt():3840,parts.value(1).toInt()>0?parts.value(1).toInt():2160);
 view.resize(target);view.open();view.stop();
 auto key=[&](int k){for(bool d:{true,false}){QKeyEvent e(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&e);}};
 key(Qt::Key_Return);key(Qt::Key_Return);key(Qt::Key_Return);
 QImage frame(target,QImage::Format_ARGB32_Premultiplied);
 std::vector<double> paint;
 for(int i=0;i<1200&&!view.finished();++i){
  view.advance();
  if(i%4==0){QElapsedTimer t;t.start();{QPainter p(&frame);view.render(&p);}paint.push_back(t.nsecsElapsed()/1e6);}
  if(i==600)frame.save(out.absoluteFilePath("fight-bench.png"));
 }
 std::sort(paint.begin(),paint.end());
 const double budget=1000.0/120;
 unsigned over=0;for(double v:paint)over+=v>budget;
 log<<QStringLiteral("%1x%2 software QPainter: paint median %3 ms, p95 %4 ms, p99 %5 ms, worst %6 ms; %7 of %8 frames over the 120 Hz budget (%9 ms)")
  .arg(target.width()).arg(target.height()).arg(paint[paint.size()/2],0,'f',2).arg(paint[paint.size()*95/100],0,'f',2).arg(paint[paint.size()*99/100],0,'f',2)
  .arg(paint.back(),0,'f',2).arg(over).arg(paint.size()).arg(budget,0,'f',2)<<Qt::endl;
 return 0;
}
}
