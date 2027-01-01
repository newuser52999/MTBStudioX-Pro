// MTBStudioX Pro Editor: Qt 6 Widgets front end over the native C++ Core.
// The native runtime (MTBStudioX Pro.exe) is a separate program and does not
// depend on Qt.
//   MTBStudioX Editor.exe [project.mtbx]
//   MTBStudioX Editor.exe --self-test <folder>   (CI: headless end-to-end check)
#include "main_window.hpp"
#include "cinema_dialog.hpp"
#include "fight_view.hpp"
#include "../Core/cpp20_check.hpp"
#include "build_stamp.hpp"
#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QDir>
#include <QSettings>
#include <QStyleFactory>
#include <QElapsedTimer>
#include <QTextStream>
#include <QTimer>
#ifdef _WIN32
#include <objbase.h>
#endif

int main(int argc,char** argv){
 QElapsedTimer since_start;since_start.start();
#ifdef _WIN32
 // COM for the UI thread (SAPI voice list, file dialogs) on every Qt
 // platform; Qt's own OleInitialize then simply reuses this apartment.
 const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 struct ComScope{HRESULT hr;~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}} com_scope{com};
#endif
 QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
 QApplication app(argc,argv);
 QApplication::setOrganizationName(QStringLiteral("MTBStudioX"));
 QApplication::setApplicationName(QStringLiteral("MTBStudioX Pro Editor"));
 QApplication::setApplicationVersion(QStringLiteral(MTBX_EDITOR_VERSION));
 QCommandLineParser parser;
 parser.setApplicationDescription(QStringLiteral("MTBStudioX Pro Editor"));
 parser.addHelpOption();parser.addVersionOption();
 QCommandLineOption self_test(QStringLiteral("self-test"),QStringLiteral("Run the end-to-end editor check in <folder> and exit."),QStringLiteral("folder"));
 parser.addOption(self_test);
 QCommandLineOption cinema_test("cinema-test","Render and verify a cinema project in a new folder.","folder");
 parser.addOption(cinema_test);
 QCommandLineOption cinema_full("cinema-test-1080p","Render and verify a 9-second Full HD cinema project.","folder");
 parser.addOption(cinema_full);
 QCommandLineOption cinema_qhd("cinema-test-1440p","Render and verify a 2560 x 1440 project.","folder");
 QCommandLineOption cinema_uhd("cinema-test-4k","Render and verify a 3840 x 2160 project.","folder");
 QCommandLineOption cinema_8k("cinema-test-8k","Render and verify a 7680 x 4320 three-shot sample.","folder");
 parser.addOption(cinema_8k);
 QCommandLineOption cinema_gpu("cinema-gpu-test","Test hardware OpenGL rendering at 1080p, 1440p, 4K and 8K.","folder");
 parser.addOption(cinema_qhd);
 parser.addOption(cinema_uhd);
 parser.addOption(cinema_gpu);
 QCommandLineOption play_fight("play-fight","Play the project's fighting game in its own window.","project");
 parser.addOption(play_fight);
 QCommandLineOption play_fight_check("play-fight-check","Play the project's fighting game by keys and write a report: <project> with the folder as the next argument.","project");
 parser.addOption(play_fight_check);
 QCommandLineOption fight_movie_check("fight-movie-check","On a disposable project copy: play a bout, export and verify replay movies: <project> with the folder as the next argument.","project");
 parser.addOption(fight_movie_check);
 QCommandLineOption fight_bench("fight-bench","Measure fight frames at a resolution: <project> <folder> [WxH] [arena id, e.g. stage].","project");
 parser.addOption(fight_bench);
 QCommandLineOption add_fighter_option("add-fighter","Add a fighter portrait to a project: <project> <image> <name> [credit].","project");
 parser.addOption(add_fighter_option);
 QCommandLineOption fight_screens_option("fight-screens","Save the 4K select screen: <project> <folder> <p1 id> <p2 id>.","project");
 parser.addOption(fight_screens_option);
 QCommandLineOption arena_check("arena-check","Generate and check the 64-layer arena in a project copy: <project> <folder>.","project");
 parser.addOption(arena_check);
 QCommandLineOption creator_test("creator-test","Design a fighter in Character Studio, store takes and check outfit revisions.","folder");
 parser.addOption(creator_test);
 QCommandLineOption startup_check(QStringLiteral("startup-check"),QStringLiteral("Print the time until the first window is painted, then exit."));
 parser.addOption(startup_check);
 parser.addPositionalArgument(QStringLiteral("project"),QStringLiteral("Project (.mtbx) to open."));
 parser.process(app);

 if(parser.isSet(self_test)){
  // Keep the self-test away from the user's real settings and recent list.
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,parser.value(self_test)+QStringLiteral("/settings"));
 }
 app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
 QFile theme(QStringLiteral(":/editor/darktheme.qss"));
 if(theme.open(QIODevice::ReadOnly))app.setStyleSheet(QString::fromUtf8(theme.readAll()));

 if(parser.isSet(cinema_gpu)){
  const QDir root(parser.value(cinema_gpu));
  int result=0;
  for(int i=2;i<=5;++i){
   const auto folder=root.filePath(i==2?"1080p":i==3?"1440p":i==4?"4k":"8k");
   const auto code=mtb::editor::cinema::test(folder,i,true);
   if(code&&!result)result=code; // Keep testing the remaining resolutions.
  }
  return result;
 }
 if(parser.isSet(cinema_8k))return mtb::editor::cinema::test(parser.value(cinema_8k),5);
 if(parser.isSet(cinema_uhd))return mtb::editor::cinema::test(parser.value(cinema_uhd),4);
 if(parser.isSet(cinema_qhd))return mtb::editor::cinema::test(parser.value(cinema_qhd),3);
 if(parser.isSet(cinema_full))return mtb::editor::cinema::test(parser.value(cinema_full),2);
 if(parser.isSet(play_fight))return mtb::editor::play_fight(parser.value(play_fight));
 if(parser.isSet(play_fight_check))return mtb::editor::play_fight_check(parser.value(play_fight_check),parser.positionalArguments().value(0));
 if(parser.isSet(fight_movie_check))return mtb::editor::fight_movie_check(parser.value(fight_movie_check),parser.positionalArguments().value(0));
 if(parser.isSet(fight_screens_option))return mtb::editor::fight_screens(parser.value(fight_screens_option),parser.positionalArguments());
 if(parser.isSet(add_fighter_option))return mtb::editor::add_fighter_cli(parser.value(add_fighter_option),parser.positionalArguments());
 if(parser.isSet(arena_check))return mtb::editor::arena_check(parser.value(arena_check),parser.positionalArguments().value(0));
 if(parser.isSet(fight_bench))return mtb::editor::fight_bench(parser.value(fight_bench),parser.positionalArguments().value(0),parser.positionalArguments().value(1),parser.positionalArguments().value(2));
 if(parser.isSet(creator_test))return mtb::editor::cinema::creator_test(parser.value(creator_test));
 if(parser.isSet(cinema_test))return mtb::editor::cinema::test(parser.value(cinema_test),0);
 const qint64 app_ms=since_start.elapsed();
 mtb::editor::MainWindow window;
 const qint64 built_ms=since_start.elapsed();
 if(parser.isSet(self_test)||parser.isSet(startup_check))window.show();
 else window.show_initial();
 if(parser.isSet(startup_check)){
  // Measured once the event loop has painted the first frame.
  QTimer::singleShot(0,&window,[&]{
   QTextStream(stdout)<<QStringLiteral("Startup: QApplication %1 ms, window built %2 ms, first frame %3 ms\n").arg(app_ms).arg(built_ms).arg(since_start.elapsed());
   app.exit(0);
  });
  return app.exec();
 }
 if(parser.isSet(self_test)){
  int code=1;
  QTimer::singleShot(0,&window,[&]{code=window.run_self_test(parser.value(self_test));window.close();app.exit(code);});
  const int result=app.exec();
  return result==0?code:result;
 }
 const auto args=parser.positionalArguments();
 if(!args.isEmpty())window.open_project(args.first());
 return app.exec();
}
