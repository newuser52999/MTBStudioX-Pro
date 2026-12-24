#include "character_runtime.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace mtb::editor {
using Scene=CharacterSession::Scene;
namespace rt=mtbx::character;

CharacterRuntime::CharacterRuntime(QWidget* parent):QWidget(parent){
 auto* layout=new QVBoxLayout(this);
 layout->setContentsMargins(8,8,8,8);layout->setSpacing(6);
 auto* tools=new QHBoxLayout;
 scene_=new QComboBox;
 scene_->addItems({tr("Live controls"),tr("Rolling hills"),tr("Uphill 16%"),tr("Flat track"),tr("Ledge climb")});
 scene_->setAccessibleName(tr("Simulation scene"));
 tools->addWidget(scene_);tools->addStretch();
 physics_=new QCheckBox(tr("Physics"));physics_->setChecked(true);
 physics_->setToolTip(tr("Capsule, velocity, support points, surface normals and ragdoll joints"));
 skeleton_=new QCheckBox(tr("Skeleton"));
 surface_=new QCheckBox;surface_->hide();
 surface_->setAccessibleName(tr("Show imported mesh"));
 tools->addWidget(surface_);
 tools->addWidget(physics_);tools->addWidget(skeleton_);
 layout->addLayout(tools);
 canvas_=new CharacterCanvas(sim_,this);canvas_->installEventFilter(this);
 layout->addWidget(canvas_,1);
 auto* transport=new QHBoxLayout;
 auto button=[&](QString text,auto fn) {
  auto* b=new QPushButton(text);
  b->setFocusPolicy(Qt::NoFocus);
  connect(b,&QPushButton::clicked,this,[this,fn]{fn();canvas_->setFocus();});
  transport->addWidget(b);
  return b;
 };
 play_=button(tr("Pause"),[this]{set_playing(!playing_);});
 button(tr("Step"),[this]{set_playing(false);advance();});
 button(tr("Reset"),[this]{reset();});
 impact_=button(tr("Impact"),[this]{action(Qt::Key_F);});
 recover_=button(tr("Recover"),[this]{action(Qt::Key_R);});
 transport->addStretch();
 speed_=new QComboBox;speed_->setAccessibleName(tr("Simulation speed"));
 for(double rate:{.25,.5,1.,1.5})speed_->addItem(QString::number(rate)+"×",rate);
 speed_->setCurrentIndex(2);
 transport->addWidget(speed_);
 layout->addLayout(transport);
 auto* scrub=new QHBoxLayout;
 timeline_=new QSlider(Qt::Horizontal);timeline_->setAccessibleName(tr("Playback frame"));
 clock_=new QLabel;
 scrub->addWidget(timeline_,1);scrub->addWidget(clock_);layout->addLayout(scrub);
 hint_=new QLabel;hint_->setWordWrap(true);hint_->setMinimumWidth(0);
 hint_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
 layout->addWidget(hint_);
 connect(surface_,&QCheckBox::toggled,this,[this](bool on){
  canvas_->show_mesh=on;canvas_->update();canvas_->setFocus();
 });
 connect(physics_,&QCheckBox::toggled,this,[this](bool on){canvas_->physics=on;canvas_->update();canvas_->setFocus();});
 connect(skeleton_,&QCheckBox::toggled,this,[this](bool on){canvas_->skeleton=on;canvas_->update();canvas_->setFocus();});
 connect(scene_,&QComboBox::currentIndexChanged,this,[this]{reset();canvas_->setFocus();});
 connect(speed_,&QComboBox::activated,this,[this]{canvas_->setFocus();});
 connect(timeline_,&QSlider::valueChanged,this,[this](int value){
  set_playing(false);
  if(!sim_.seek(value))error_=tr("Pose unavailable at this frame.");
  else error_.clear();
  sync();
 });
 connect(timeline_,&QSlider::sliderReleased,this,[this]{canvas_->setFocus();});
 timer_.setInterval(8);timer_.setTimerType(Qt::PreciseTimer);
 connect(&timer_,&QTimer::timeout,this,[this]{
  // Bound catch-up after a busy UI event without changing the solver step.
  accumulator_+=std::min(.10,double(elapsed_.nsecsElapsed())*1e-9)*speed_->currentData().toDouble();
  elapsed_.restart();
  while(playing_&&accumulator_>=rt::physics_step){
   accumulator_-=rt::physics_step;advance();
  }
 });
}

void CharacterRuntime::configure(const character::CharacterModel& model){
 const bool first=sim_.rig().joints.empty();
 const auto previous=sim_.revision();
 if(!sim_.configure(model)){
  error_=tr("Unable to build the preview rig.");set_playing(false);
 }else{
  if(first){error_.clear();set_playing(true);}
  if(mesh_&&previous!=sim_.revision()){
   bind_mesh();
   if(first&&canvas_->mesh.source())surface_->setChecked(!mesh_->skin.empty());
  }
 }
 sync();
}

void CharacterRuntime::set_mesh(std::shared_ptr<const GlbMesh> mesh,const QString& caption){
 mesh_=std::move(mesh);caption_=caption;
 bind_mesh();
 if(canvas_->mesh.source())surface_->setChecked(!mesh_->skin.empty());
}

void CharacterRuntime::bind_mesh(){
 const QSignalBlocker block(surface_);
 const bool bound=canvas_->mesh.bind(mesh_,sim_);
 surface_->setVisible(bool(mesh_));
 surface_->setEnabled(bound);
 if(!bound)surface_->setChecked(false);
 surface_->setText(bound?canvas_->mesh.status():tr("Unmapped mesh"));
 surface_->setToolTip(caption_+" · "+(bound?tr("Toggle imported surface"):canvas_->mesh.status()));
 canvas_->show_mesh=bound&&surface_->isChecked();
 canvas_->drawn_mesh=false;
 canvas_->update();
}

bool CharacterRuntime::mesh_visible()const{return canvas_->show_mesh&&canvas_->drawn_mesh;}

void CharacterRuntime::clear_input(){held_.clear();input_={};}

void CharacterRuntime::showEvent(QShowEvent* event){
 QWidget::showEvent(event);
 canvas_->setFocus();set_playing(playing_);
}
void CharacterRuntime::hideEvent(QHideEvent* event){
 timer_.stop();clear_input();QWidget::hideEvent(event);
}

void CharacterRuntime::set_playing(bool on){
 playing_=on;timer_.stop();elapsed_.start();accumulator_=0;
 if(on&&isVisible()&&!sim_.rig().joints.empty())timer_.start();
 play_->setText(on?tr("Pause"):tr("Play"));
}

void CharacterRuntime::reset(){
 clear_input();error_.clear();
 const bool ok=sim_.reset(static_cast<Scene>(scene_->currentIndex()));
 if(!ok)error_=tr("Unable to initialise this scene.");
 canvas_->home();set_playing(ok);sync();
}

void CharacterRuntime::sync(){
 const bool live=sim_.scene()==Scene::Live;
 impact_->setVisible(live);recover_->setVisible(live);
 impact_->setEnabled(!sim_.ragdoll());recover_->setEnabled(sim_.state()==rt::RagdollState::Resting);
 timeline_->setVisible(!live);clock_->setVisible(!live);
 if(!live){
  const QSignalBlocker block(timeline_);
  timeline_->setRange(0,sim_.duration());timeline_->setValue(sim_.tick());
  clock_->setText(QStringLiteral("%1 / %2 s").arg(sim_.tick()/60.,0,'f',2).arg(sim_.duration()/60));
 }
 const auto hint=live?tr("WASD move  ·  Shift run  ·  Space jump  ·  F impact  ·  R recover  ·  P pause  ·  Drag to orbit  ·  Scroll to zoom"):
  tr("Drag the timeline to seek  ·  P play or pause  ·  Drag to orbit  ·  Scroll to zoom");
 const auto text=error_.isEmpty()?hint:error_;
 if(hint_->text()!=text)hint_->setText(text);
 canvas_->update();
}

void CharacterRuntime::advance(){
 const double horizontal=held_.contains(Qt::Key_D)-held_.contains(Qt::Key_A);
 const double forward=held_.contains(Qt::Key_W)-held_.contains(Qt::Key_S);
 const double y=canvas_->yaw();
 input_.x=horizontal*std::cos(y)-forward*std::sin(y);
 input_.z=-horizontal*std::sin(y)-forward*std::cos(y);
 input_.run=held_.contains(Qt::Key_Shift);
 const bool ok=sim_.step(input_);
 const bool recovery=input_.recover;
 input_={};
 if(!ok){
  error_=recovery?tr("Recovery blocked. Wait for clear space or reset."):
                   tr("Simulation blocked. Reset to return to the start.");
  set_playing(false);clear_input();
 }else error_.clear();
 sync();
}

void CharacterRuntime::action(int key){
 if(key==Qt::Key_P){set_playing(!playing_);return;}
 if(sim_.scene()!=Scene::Live)return;
 if(key==Qt::Key_Space)input_.jump=true;
 if(key==Qt::Key_F&&!sim_.ragdoll())input_.impact=true;
 if(key==Qt::Key_R&&sim_.state()==rt::RagdollState::Resting)input_.recover=true;
}
bool CharacterRuntime::eventFilter(QObject* object,QEvent* event){
 if(object==canvas_){
  if(event->type()==QEvent::FocusOut)clear_input();
  if(event->type()==QEvent::KeyPress||event->type()==QEvent::KeyRelease){
   const auto* key=static_cast<QKeyEvent*>(event);
   switch(key->key()){
    case Qt::Key_W:case Qt::Key_A:case Qt::Key_S:case Qt::Key_D:case Qt::Key_Shift:
    case Qt::Key_Space:case Qt::Key_F:case Qt::Key_R:case Qt::Key_P:
     if(!key->isAutoRepeat()){
      if(event->type()==QEvent::KeyPress){held_.insert(key->key());action(key->key());}
      else held_.remove(key->key());
     }
     return true;
   }
  }
 }
 return QWidget::eventFilter(object,event);
}

// Exercise the same key event filter, widgets and fixed steps that users see.
bool CharacterRuntime::self_test(QString& log){
 const auto key=[&](int k,bool down=true){
  QKeyEvent event(down?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);
  QApplication::sendEvent(canvas_,&event);
 };
 const auto check=[&](bool ok,QString name){
  log+=QStringLiteral("%1 Live runtime %2\n").arg(ok?"PASS":"FAIL",name);return ok;
 };
 scene_->setCurrentIndex(0);reset();key(Qt::Key_P);
 if(!check(!playing_&&!timer_.isActive(),"pause"))return false;
 const double x=sim_.body().feet.x;
 for(int i=0;i<10;++i)advance();
 if(!check(sim_.body().support==2&&sim_.body().feet.x>x,"platform carry"))return false;
 key(Qt::Key_W);advance();
 const double walk=sim_.animation().forward_speed;
 key(Qt::Key_Shift);advance();
 if(!check(walk>0&&sim_.animation().forward_speed>walk,"walk and run"))return false;
 key(Qt::Key_Space);advance();
 if(!check(!sim_.body().support&&sim_.body().velocity.y>0,"jump"))return false;
 QFocusEvent lost(QEvent::FocusOut);QApplication::sendEvent(canvas_,&lost);
 for(int i=0;i<120;++i)advance();
 if(!check(sim_.body().support&&held_.isEmpty(),"focus release and landing"))return false;
 reset();set_playing(false);key(Qt::Key_F);advance();
 if(!check(sim_.state()==rt::RagdollState::Falling,"impact"))return false;
 for(int i=0;i<500&&!recover_->isEnabled()&&error_.isEmpty();++i)advance();
 if(!check(recover_->isEnabled(),"settling"))return false;
 recover_->click();
 for(unsigned i=0;i<rt::Ragdoll::recovery_ticks;++i)advance();
 if(!check(!sim_.ragdoll()&&sim_.body().support,"return to control"))return false;
 skeleton_->setChecked(true);
 const QImage overlay=canvas_->grab().toImage();
 if(mesh_&&!mesh_->skin.empty()){
  if(!check(mesh_visible(),"skinned surface after recovery"))return false;
  surface_->setChecked(false);
  if(!check(overlay!=canvas_->grab().toImage(),"toggle imported surface"))return false;
  surface_->setChecked(true);
 }
 physics_->setChecked(false);
 if(!check(!overlay.isNull()&&overlay!=canvas_->grab().toImage(),"physics overlay"))return false;
 physics_->setChecked(true);
 for(int scene=1;scene<=4;++scene){
  scene_->setCurrentIndex(scene);set_playing(false);
  timeline_->setValue(scene==4?62:260);
  if(!check(scene==4?sim_.climb().hands[0]==rt::Support::Ledge:
            sim_.animation().jump_phase==rt::JumpPhase::Flight,scene_->currentText()))return false;
  if(mesh_&&!mesh_->skin.empty()){
   canvas_->grab();
   if(!check(mesh_visible(),"imported mesh on "+scene_->currentText()))return false;
  }
  timeline_->setValue(sim_.duration());advance();
  if(!check(sim_.tick()==0&&error_.isEmpty(),"loop"))return false;
 }
 scene_->setCurrentIndex(1);timeline_->setValue(189);
 return check(!playing_&&sim_.tick()==189&&sim_.pose().world.size()==52,"seek and rig");
}
}
