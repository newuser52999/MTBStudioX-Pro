#include "character_runtime.hpp"
#include "mtbx/character/two_bone_ik.hpp"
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
 clip_row_=new QWidget;
 auto* clips=new QHBoxLayout(clip_row_);clips->setContentsMargins(0,0,0,0);
 texture_=new QCheckBox(tr("Texture"));texture_->setChecked(true);
 clip_=new QComboBox;clip_->setObjectName("glbClip");
 clip_->setAccessibleName(tr("Embedded animation"));
 clip_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
 clip_->setMinimumWidth(105);
 clip_seek_=new QSlider(Qt::Horizontal);clip_seek_->setObjectName("clipTime");
 clip_seek_->setAccessibleName(tr("Clip time"));
 clip_time_=new QLabel;
 clips->addWidget(texture_);clips->addWidget(clip_,2);clips->addWidget(clip_seek_,3);clips->addWidget(clip_time_);
 layout->addWidget(clip_row_);clip_row_->hide();
 morph_row_=new QWidget;
 auto* shapes=new QHBoxLayout(morph_row_);shapes->setContentsMargins(0,0,0,0);
 morph_=new QComboBox;morph_->setObjectName("morphTarget");morph_->setAccessibleName(tr("Morph target"));
 morph_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);morph_->setMinimumWidth(80);
 weight_=new QSlider(Qt::Horizontal);weight_->setObjectName("morphWeight");
 weight_->setRange(0,100);weight_->setAccessibleName(tr("Morph weight"));
 weight_text_=new QLabel;
 automatic_=new QCheckBox(tr("Auto"));automatic_->setToolTip(tr("Follow clip or default mesh weights"));
 shapes->addWidget(new QLabel(tr("Morph")));shapes->addWidget(morph_,2);shapes->addWidget(weight_,3);
 shapes->addWidget(weight_text_);shapes->addWidget(automatic_);
 layout->addWidget(morph_row_);morph_row_->hide();

 lighting_=new QWidget;
 auto* lights=new QHBoxLayout(lighting_);lights->setContentsMargins(0,0,0,0);
 pbr_=new QCheckBox(tr("PBR"));pbr_->setChecked(true);
 pbr_->setToolTip(tr("Physically based lighting on the graphics device"));
 shadows_=new QCheckBox(tr("Shadows"));shadows_->setChecked(true);
 sun_=new QSlider(Qt::Horizontal);sun_->setAccessibleName(tr("Sun azimuth"));
 sun_->setRange(-180,180);sun_->setValue(canvas_->sun_degrees);
 auto* angle=new QLabel;
 const auto updateSun=[this,angle](int value){
  canvas_->sun_degrees=value;angle->setText(QStringLiteral("%1°").arg(value));canvas_->update();
 };
 updateSun(sun_->value());
 lights->addWidget(pbr_);lights->addWidget(shadows_);lights->addWidget(new QLabel(tr("Sun")));
 lights->addWidget(sun_,1);lights->addWidget(angle);
 motion_=new QCheckBox(tr("Hair + cloth"));motion_->setChecked(true);
 motion_->setToolTip(tr("Simulate hair and cloth on tagged GLB materials"));
 lights->addWidget(motion_);
 connect(motion_,&QCheckBox::toggled,this,[this]{canvas_->motion={};sync();canvas_->setFocus();});
 layout->addWidget(lighting_);lighting_->hide();
 connect(pbr_,&QCheckBox::toggled,this,[this](bool on){
  canvas_->pbr=on;shadows_->setEnabled(on);sun_->setEnabled(on);canvas_->update();canvas_->setFocus();
 });
 connect(shadows_,&QCheckBox::toggled,this,[this](bool on){canvas_->shadows=on;canvas_->update();canvas_->setFocus();});
 connect(sun_,&QSlider::valueChanged,this,updateSun);
 connect(sun_,&QSlider::sliderReleased,this,[this]{canvas_->setFocus();});
 connect(texture_,&QCheckBox::toggled,this,[this](bool on){canvas_->textures=on;canvas_->update();canvas_->setFocus();});
 connect(clip_,&QComboBox::currentIndexChanged,this,[this](int index){
  playback_.clip=index-1;
  clip_offset_=sim_.duration()?0:-sim_.tick()/60.;
  sync();canvas_->setFocus();
 });
 connect(clip_seek_,&QSlider::valueChanged,this,[this](int ms){
  set_playing(false);
  clip_offset_=ms*.001-sim_.tick()/60.;
  sync();
 });
 connect(clip_seek_,&QSlider::sliderReleased,this,[this]{canvas_->setFocus();});
 connect(morph_,&QComboBox::currentIndexChanged,this,[this]{sync();canvas_->setFocus();});
 connect(weight_,&QSlider::valueChanged,this,[this](int value){
  if(morph_->currentIndex()<0)return;
  playback_.overrides[std::size_t(morph_->currentIndex())]=float(value)*.01f;
  sync();
 });
 connect(weight_,&QSlider::sliderReleased,this,[this]{canvas_->setFocus();});
 connect(automatic_,&QCheckBox::toggled,this,[this](bool on){
  if(morph_->currentIndex()<0)return;
  auto& manual=playback_.overrides[std::size_t(morph_->currentIndex())];
  if(on)manual.reset();else manual=float(weight_->value())*.01f;
  sync();canvas_->setFocus();
 });
 hint_=new QLabel;hint_->setWordWrap(true);hint_->setMinimumWidth(0);
 hint_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
 layout->addWidget(hint_);
 connect(surface_,&QCheckBox::toggled,this,[this](bool on){
  canvas_->show_mesh=on;sync();canvas_->setFocus();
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
   clip_offset_=0;
   bind_mesh();
   if(first&&canvas_->mesh.source())surface_->setChecked(!mesh_->skin.empty());
  }
 }
 sync();
}

void CharacterRuntime::set_mesh(std::shared_ptr<const GlbMesh> mesh,const QString& caption){
 mesh_=std::move(mesh);caption_=caption;
 playback_={};clip_offset_=0;
 const QSignalBlocker lock_clip(clip_),lock_morph(morph_);
 clip_->clear();clip_->addItem(tr("Runtime only"));morph_->clear();
 if(mesh_){
  for(const auto& clip:mesh_->clips)clip_->addItem(clip.name);
  for(const auto& target:mesh_->morphs)morph_->addItem(target.name);
  playback_.overrides.resize(mesh_->morphs.size());
 }
 motion_->setVisible(mesh_&&std::any_of(mesh_->parts.begin(),mesh_->parts.end(),[](const GlbPart& p){
  return p.motion!=GlbMotion::Fixed;
 }));
 canvas_->motion={};
 texture_->setVisible(mesh_&&!mesh_->textures.empty());
 clip_->setVisible(mesh_&&!mesh_->clips.empty());
 bind_mesh();
 if(canvas_->mesh.source())surface_->setChecked(!mesh_->skin.empty());
 sync();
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
 clear_input();error_.clear();clip_offset_=0;
 const bool ok=sim_.reset(static_cast<Scene>(scene_->currentIndex()));
 if(!ok)error_=tr("Unable to initialise this scene.");
 canvas_->motion.reset();canvas_->home();set_playing(ok);sync();
}

bool CharacterRuntime::sync_mesh(){
 const bool on=canvas_->show_mesh&&canvas_->mesh.source();
 lighting_->setVisible(on);
 clip_row_->setVisible(on&&(!mesh_->textures.empty()||!mesh_->clips.empty()));
 morph_row_->setVisible(on&&!mesh_->morphs.empty());
 canvas_->posed={};
 if(!on){canvas_->motion.reset();return true;}
 const bool selected=playback_.clip>=0;
 clip_seek_->setVisible(selected);clip_time_->setVisible(selected);
 if(selected){
  const auto& clip=mesh_->clips[std::size_t(playback_.clip)];
  const double elapsed=sim_.tick()/60.+clip_offset_;
  double seconds=clip.duration>0?std::fmod(elapsed,clip.duration):0;
  if(seconds<0)seconds+=clip.duration;
  playback_.seconds=seconds;
  const QSignalBlocker block(clip_seek_);
  clip_seek_->setRange(0,std::max(0,int(std::ceil(clip.duration*1000))-1));
  clip_seek_->setValue(int(std::round(seconds*1000)));
  clip_time_->setText(QStringLiteral("%1 / %2 s").arg(seconds,0,'f',2).arg(clip.duration,0,'f',2));
 }
 if(!canvas_->mesh.evaluate(sim_,playback_,canvas_->posed)){
  canvas_->posed={};
  return false;
 }
 if(motion_->isChecked()&&!canvas_->motion.update(sim_,canvas_->mesh,canvas_->posed))return false;
 if(morph_->currentIndex()>=0){
  const auto i=std::size_t(morph_->currentIndex());
  const QSignalBlocker lock_weight(weight_),lock_auto(automatic_);
  const auto w=canvas_->posed.weights[i];
  weight_->setValue(int(std::round(std::clamp(w,0.f,1.f)*100)));
  weight_text_->setText(QString::number(double(w)*100,'f',0)+"%");
  automatic_->setChecked(!playback_.overrides[i]);
 }
 return true;
}

void CharacterRuntime::sync(){
 const bool valid_mesh=sync_mesh();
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
 const auto text=!valid_mesh?tr("Invalid clip pose. Choose Runtime only."):error_.isEmpty()?hint:error_;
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
 const auto* impact_pose=input_.impact&&canvas_->show_mesh&&!canvas_->posed.pose.world.empty()
  ?&canvas_->posed.pose:nullptr;
 const bool ok=sim_.step(input_,impact_pose);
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
 if(mesh_&&!mesh_->clips.empty()){
  if(!check(clip_->count()>=3&&morph_->count()>=2&&!mesh_->textures.empty(),"embedded assets"))return false;
  clip_->setCurrentIndex(0);
  const auto textured=canvas_->grab().toImage();
#ifdef Q_OS_WIN
  if(!check(canvas_->computed,"compute skinning and morphs"))return false;
  if(!check(canvas_->rendered_pbr,"PBR "+canvas_->gpu.backend()+" "+canvas_->gpu.adapter()))return false;
#endif
  if(canvas_->rendered_pbr){
   shadows_->setChecked(false);
   if(!check(textured!=canvas_->grab().toImage(),"dynamic shadows"))return false;
   shadows_->setChecked(true);
   sun_->setValue(92);
   if(!check(textured!=canvas_->grab().toImage(),"sun rotation"))return false;
   sun_->setValue(-38);
   pbr_->setChecked(false);
   const auto fallback=canvas_->grab().toImage();
   if(!check(mesh_visible()&&!canvas_->rendered_pbr&&textured!=fallback,"CPU fallback"))return false;
   pbr_->setChecked(true);
  }
  texture_->setChecked(false);
  if(!check(mesh_visible()&&textured!=canvas_->grab().toImage(),"textured triangles"))return false;
  texture_->setChecked(true);
  clip_->setCurrentIndex(1);
  clip_seek_->setValue(1250);
  if(!check(!playing_&&mesh_visible()&&canvas_->grab().toImage()!=textured&&
     std::abs(playback_.seconds-1.25)<1.e-6,"clip seek and skinning"))return false;
  const auto wave=canvas_->grab().toImage();
  morph_->setCurrentIndex(1);weight_->setValue(0);
  if(!check(!automatic_->isChecked()&&wave!=canvas_->grab().toImage(),"manual morph"))return false;
  automatic_->setChecked(true);
  if(!check(wave==canvas_->grab().toImage(),"restore animated morph"))return false;
  clip_->setCurrentIndex(2);clip_seek_->setValue(2999);advance();
  if(!check(playback_.seconds<.02&&canvas_->posed.weights[1]==0,"clip wrap"))return false;
  clip_->setCurrentIndex(1);
 }
 const double x=sim_.body().feet.x;
 for(int i=0;i<10;++i)advance();
 if(!check(sim_.body().support==2&&sim_.body().feet.x>x,"platform carry"))return false;
 if(mesh_&&!motion_->isHidden()){
  bool hair=false,cloth=false;
  for(const auto& particle:canvas_->motion.particles()){
   if(rt::ik_length(rt::ik_sub(particle.position,particle.target))<.001*sim_.scale())continue;
   hair|=particle.kind==GlbMotion::Hair;cloth|=particle.kind==GlbMotion::Cloth;
  }
  if(!check(hair&&cloth,"hair and cloth dynamics"))return false;
  motion_->setChecked(false);
  if(!check(canvas_->motion.particles().empty(),"disable secondary motion"))return false;
  motion_->setChecked(true);
 }
 key(Qt::Key_W);advance();
 const double walk=sim_.animation().forward_speed;
 key(Qt::Key_Shift);advance();
 if(!check(walk>0&&sim_.animation().forward_speed>walk,"walk and run"))return false;
 key(Qt::Key_Space);advance();
 if(!check(!sim_.body().support&&sim_.body().velocity.y>0,"jump"))return false;
 QFocusEvent lost(QEvent::FocusOut);QApplication::sendEvent(canvas_,&lost);
 for(int i=0;i<120;++i)advance();
 if(!check(sim_.body().support&&held_.isEmpty(),"focus release and landing"))return false;
 reset();set_playing(false);
 if(playback_.clip>=0)clip_seek_->setValue(1250);
 key(Qt::Key_F);advance();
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
 if(playback_.clip>=0){clip_seek_->setValue(1000);skeleton_->setChecked(false);}
 return check(!playing_&&sim_.tick()==189&&sim_.pose().world.size()==52,"seek and rig");
}
}
