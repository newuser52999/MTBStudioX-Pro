#include "../Source/Editor/character_runtime.hpp"
#include <QApplication>
#include <QDir>
#include <QComboBox>
#include <QSlider>
#include <QTimer>
#include <iostream>

int main(int argc,char** argv){
 QApplication app(argc,argv);
 mtb::editor::CharacterRuntime preview;
 preview.resize(840,640);preview.show();
 for(double h:{1.2,1.7,2.,2.4,3.2}){
  mtb::character::CharacterModel m;
  if(!m.set_body(mtb::character::Body::Height,h))return 4;
  preview.configure(m);app.processEvents();
  QString report;
  if(!preview.self_test(report)){std::cerr<<h<<" m\n"<<report.toStdString();return 1;}
 }
 if(argc>1){
  const QDir out(QString::fromLocal8Bit(argv[1]));
  auto* scene=preview.findChildren<QComboBox*>().first();
  auto* seek=preview.findChild<QSlider*>();
  for(int i=0;i<5;++i){
   scene->setCurrentIndex(i);
   if(i)seek->setValue(i==4?62:189);
   preview.grab().save(out.filePath(QString("scene%1.png").arg(i)));
  }
 }
 auto* scene=preview.findChildren<QComboBox*>().first();
 scene->setCurrentIndex(2);
 QTimer::singleShot(200,&preview,[&]{
  auto* seek=preview.findChild<QSlider*>();
  if(seek->value()==0){app.exit(2);return;}
  preview.hide();const int stopped=seek->value();
  QTimer::singleShot(80,&preview,[&,stopped,seek]{app.exit(seek->value()==stopped?0:3);});
 });
 app.setQuitOnLastWindowClosed(false);
 return app.exec();
}
