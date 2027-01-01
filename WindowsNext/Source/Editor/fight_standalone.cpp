// Standalone fighting game: --play-fight <project.mtbx> opens an exported or
// working project's fighters, arena choice and saved fight settings in one
// window (no editor). --play-fight-check <project> <folder> plays it the way
// a player would (keys through the menus, a full bout) and writes a report.
// Controllers: Core SdlGamepads when the build has SDL3 (MTB_ENABLE_SDL3).
#include "editor_document.hpp"
#include "fight_view.hpp"
#include "player_sprite.hpp"
#include "../Core/sdl_gamepads.hpp"
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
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
 if(!check(load(doc,view,project,why),"open project "+project+" "+why))return 2;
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
}
