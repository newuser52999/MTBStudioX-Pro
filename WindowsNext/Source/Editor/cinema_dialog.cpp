#include "cinema_dialog.hpp"
#include "cinema_project.hpp"
#include "cinema_renderer.hpp"
#include "editor_document.hpp"
#include "glb_mesh.hpp"
#include <QComboBox>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QSlider>
#include <QVBoxLayout>

namespace mtb::editor::cinema {
namespace {
class Dialog final:public QDialog {
 EditorDocument& doc;
 Scene scene;
 QOffscreenSurface preview_surface,film_surface;
 std::unique_ptr<Renderer> preview;
 QTemporaryDir temp;
 QThread* worker=nullptr;
 QTimer debounce,playback;
 QWidget* controls;
 QLabel *picture,*status,*position;
 QCheckBox* face;
 QComboBox *suit,*gait,*quality;
 QDoubleSpinBox* speed;
 QLineEdit* shots;
 QSlider* scrub;
 QProgressBar* progress;
 QPushButton *model,*movie,*stop,*play;
 QString result;
 bool cancelled=false;
 void pause(){
  playback.stop();play->setText(tr("Play"));
 }
 void draw(){
  if(!preview)return;
  const int i=scrub->value();
  auto frame=preview->frame(scene,i);
  if(frame.isNull()){picture->setText(tr("Could not draw this frame."));pause();return;}
  picture->setPixmap(QPixmap::fromImage(frame));
  position->setText(tr("%1 / %2   ·   %3 s").arg(i+1).arg(scene.recipe.frames)
                    .arg(double(scene.recipe.frames)/fps,0,'f',2));
 }
 void update_scene(){
  debounce.stop();pause();
  auto r=Recipe::from(doc.character(),{});
  r.appearance=doc.state().value("appearance").toObject();
  r.palette=suit->currentIndex();r.gait=gait->currentIndex();r.quality=quality->currentIndex();
  r.portrait=!r.studio()&&face->isChecked();
  r.shots=shots->text();r.speed=speed->value();
  preview.reset();
  const bool valid=scene.build(r);
  model->setEnabled(valid);movie->setEnabled(false);play->setEnabled(false);scrub->setEnabled(false);
  if(!valid){
   picture->clear();position->clear();
   status->setText(tr("Enter wide, portrait, track or reveal with at least 2 frames each. Limit 32 shots and 720 frames."));return;
  }
  scrub->setRange(0,scene.recipe.frames-1);
  auto renderer=std::make_unique<Renderer>();
  const auto error=renderer->init(preview_surface,scene,{640,360});
  if(!error.isEmpty()){picture->setText(error);return;}
  picture->setToolTip(renderer->driver());
  preview=std::move(renderer);
  movie->setEnabled(true);play->setEnabled(true);scrub->setEnabled(true);
  status->setText(tr("Render adds the model and one video clip per shot to this project."));
  draw();
 }
 void finish(){
  worker->wait();delete worker;worker=nullptr;
  controls->setEnabled(true);movie->setEnabled(true);model->setEnabled(true);
  stop->setText(tr("Close"));progress->hide();
  if(cancelled){status->setText(tr("Cancelled. No assets were added."));return;}
  if(result.isEmpty())result=insert_take(doc,scene.recipe,scene.glb(),temp.filePath("preview.mp4"),&model_id);
  if(result.isEmpty())accept();
  else status->setText(result);
 }
 void render(){
  if(worker)return;
  pause();
  if(!temp.isValid()){status->setText(temp.errorString());return;}
  const auto path=temp.filePath("preview.mp4");
  if(QFile::exists(path)&&!QFile::remove(path)){status->setText(tr("Cannot clear the temporary film."));return;}
  controls->setEnabled(false);movie->setEnabled(false);model->setEnabled(false);
  stop->setText(tr("Cancel render"));progress->setRange(0,scene.recipe.frames);progress->setValue(0);progress->show();
  status->setText(tr("Rendering %1 × %2 at 24 fps…").arg(scene.recipe.size().width()).arg(scene.recipe.size().height()));
  cancelled=false;
  worker=QThread::create([this,path]{
   result=encode_movie(film_surface,scene,path,info,[this](int n,const QString& codec){
    if(n==0)QMetaObject::invokeMethod(this,[this,codec]{
     if(!cancelled)status->setText(tr("Rendering %1 × %2 at 24 fps with %3")
       .arg(scene.recipe.size().width()).arg(scene.recipe.size().height()).arg(codec));
    },Qt::QueuedConnection);
    QMetaObject::invokeMethod(this,[this,n]{progress->setValue(n);},Qt::QueuedConnection);
   });
  });
  connect(worker,&QThread::finished,this,[this]{finish();},Qt::QueuedConnection);
  worker->start();
 }
 void reject()override{
  if(worker){cancelled=true;worker->requestInterruption();status->setText(tr("Stopping…"));return;}
  QDialog::reject();
 }
public:
 RenderInfo info;
 quint64 model_id=0;
 Dialog(EditorDocument& document,QWidget* parent):QDialog(parent),doc(document){
  setWindowTitle(tr("Character cinema"));
  auto r=Recipe::from(doc.character(),doc.state().value("cinema").toObject());
  if(!r.validate())r=Recipe::from(doc.character(),{});
  if(!doc.state().value("cinema").toObject().contains("palette"))r.palette=3;
  auto* layout=new QVBoxLayout(this);
  auto* title=new QLabel(tr("%1    ·    %2 m").arg(r.name).arg(r.height,0,'f',2));
  title->setTextFormat(Qt::PlainText);title->setWordWrap(true);title->setObjectName("Heading");
  layout->addWidget(title);
  picture=new QLabel;picture->setObjectName("CinemaPreview");picture->setFixedSize(640,360);picture->setAlignment(Qt::AlignCenter);
  picture->setWordWrap(true);layout->addWidget(picture,0,Qt::AlignCenter);
  controls=new QWidget;
  auto* inputs=new QVBoxLayout(controls);inputs->setContentsMargins(0,0,0,0);
  auto* transport=new QHBoxLayout;
  play=new QPushButton(tr("Play"));position=new QLabel;position->setMinimumWidth(155);scrub=new QSlider(Qt::Horizontal);
  transport->addWidget(play);transport->addWidget(scrub,1);transport->addWidget(position);
  inputs->addLayout(transport);
  auto* options=new QHBoxLayout;
  auto combo=[&](QString titleText,const QStringList& values,int index){
   auto* box=new QComboBox;box->addItems(values);box->setCurrentIndex(index);
   options->addWidget(new QLabel(titleText));options->addWidget(box,1);return box;
  };
  suit=combo(tr("Look"),{tr("Ember suit"),tr("Polar suit"),tr("Lagoon suit"),tr("Studio character")},r.palette);gait=combo(tr("Gait"),gaits,r.gait);
  speed=new QDoubleSpinBox;speed->setRange(.5,1.5);speed->setSingleStep(.05);speed->setValue(r.speed);speed->setSuffix("×");
  options->addWidget(speed);
  quality=combo(tr("Output"),{"360p","720p","1080p","1440p","4K UHD","8K UHD"},r.quality);
  inputs->addLayout(options);
  auto* shot_row=new QHBoxLayout;
  shots=new QLineEdit(r.shots);shots->setMaxLength(512);shots->setObjectName("CinemaShots");
  shot_row->addWidget(new QLabel(tr("Shots at 24 fps")));shot_row->addWidget(shots,1);
  auto* append=new QComboBox;append->addItem(tr("Add shot…"));append->addItems(moves);
  connect(append,&QComboBox::activated,this,[this,append](int i){
   if(i>0)shots->setText(shots->text()+(shots->text().isEmpty()?"":",")+moves.at(i-1)+":48");
   append->setCurrentIndex(0);
  });
  face=new QCheckBox(tr("Show face"));face->setChecked(r.portrait);
  face->setToolTip(tr("Adapted LPS Head, Lee Perry-Smith (CC BY 3.0). Include the credit from Third-Party Notices when publishing."));
  // Studio characters have their own face and hairstyle controls.
  auto updateFaceOption=[this]{face->setVisible(suit->currentIndex()!=palettes.indexOf("studio"));};
  connect(suit,&QComboBox::currentIndexChanged,this,updateFaceOption);
  updateFaceOption();
  shot_row->addWidget(face);
  shot_row->addWidget(append);inputs->addLayout(shot_row);layout->addWidget(controls);
  status=new QLabel;status->setTextFormat(Qt::PlainText);status->setWordWrap(true);status->setMaximumWidth(640);layout->addWidget(status);
  progress=new QProgressBar;progress->hide();layout->addWidget(progress);
  auto* buttons=new QHBoxLayout;buttons->addStretch();
  model=new QPushButton(tr("Add animated GLB"));movie=new QPushButton(tr("Render to timeline"));stop=new QPushButton(tr("Close"));
  movie->setObjectName("RenderFilm");
  for(auto* b:{play,model,movie,stop})b->setAutoDefault(false);
  buttons->addWidget(model);buttons->addWidget(movie);buttons->addWidget(stop);layout->addLayout(buttons);
  connect(stop,&QPushButton::clicked,this,[this]{reject();});
  connect(model,&QPushButton::clicked,this,[this]{
   const auto error=insert_take(doc,scene.recipe,scene.glb(),{},&model_id);
   if(error.isEmpty())accept();else status->setText(error);
  });
  connect(movie,&QPushButton::clicked,this,[this]{render();});
  connect(scrub,&QSlider::valueChanged,this,[this]{draw();});
  connect(play,&QPushButton::clicked,this,[this]{
   if(playback.isActive()){pause();return;}
   if(scrub->value()==scrub->maximum())scrub->setValue(0);
   play->setText(tr("Pause"));playback.start(1000/fps);
  });
  connect(&playback,&QTimer::timeout,this,[this]{
   if(scrub->value()==scrub->maximum())pause();else scrub->setValue(scrub->value()+1);
  });
  debounce.setSingleShot(true);
  auto schedule=[this]{pause();model->setEnabled(false);movie->setEnabled(false);debounce.start(180);};
  connect(face,&QCheckBox::toggled,this,schedule);
  for(auto* box:{suit,gait,quality})connect(box,&QComboBox::currentIndexChanged,this,schedule);
  connect(speed,&QDoubleSpinBox::valueChanged,this,schedule);
  connect(shots,&QLineEdit::textChanged,this,schedule);
  connect(&debounce,&QTimer::timeout,this,[this]{update_scene();});
  for(auto* surface:{&preview_surface,&film_surface}){surface->setFormat(format());surface->create();}
  update_scene();
 }
 ~Dialog()override{
  if(worker){worker->requestInterruption();worker->wait();delete worker;}
 }
};
}

quint64 edit(EditorDocument& doc,QWidget* parent,RenderInfo* report){
 Dialog dialog(doc,parent);
 const int result=dialog.exec();
 if(report)*report=dialog.info;
 if(result!=QDialog::Accepted)return 0;
 Q_EMIT doc.message(QObject::tr("Cinema take added to project assets."));
 return dialog.model_id;
}
}
