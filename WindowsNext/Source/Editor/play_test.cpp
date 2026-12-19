#include "play_test.hpp"
#include "../AppShell/stage_object_editor.hpp"
#include <QKeyEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace mtb::editor {

PlayTestView::PlayTestView(QWidget* parent):QWidget(parent){
 setFocusPolicy(Qt::StrongFocus);
 setMinimumSize(320,200);
 timer_.setTimerType(Qt::PreciseTimer);
 connect(&timer_,&QTimer::timeout,this,&PlayTestView::tick);
}

bool PlayTestView::start(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,QString& why,
                        const std::filesystem::path& project_folder,const blueprint_native::MovieInfo& movie){
 stop();
 using app::stage_edit::StageProblem;
 const auto check=app::stage_edit::check_stage(objects,points,stage::StagePlay::player_width,stage::StagePlay::player_height);
 if(!check.playable()&&check.problem!=StageProblem::NoStartPoint){
  why=tr("This stage %1.").arg(QString::fromWCharArray(app::stage_edit::problem_text(check.problem)));
  if(check.problem==StageProblem::StartPointInSolid)why+=tr(" (start point S%1, object %2)").arg(check.id).arg(check.other_id);
  else if(check.problem==StageProblem::StartPointOffGround)why+=tr(" (start point S%1)").arg(check.id);
  else if(check.id)why+=tr(" (object %1%2)").arg(check.id).arg(check.other_id?tr(" and %1").arg(check.other_id):QString());
  return false;
 }
 if(!game_.load(objects,points)){why=tr("This stage could not be played. It needs ground to stand on.");return false;}
 input_={};left_=right_=false;failures_=0;camera_x_=0;
 driver_.reset();
 blueprints_.start(project_folder,{[this](blueprint_native::GameState& s){s=app::blueprint_play::read(game_);return true;},
  [movie](blueprint_native::MovieInfo& m){m=movie;return true;}});
 clock_.start();timer_.start(16);
 setFocus(Qt::OtherFocusReason);
 Q_EMIT status_changed(tr("Play test: A/D or arrows move, Space jumps, J attack, K shield, L heal, R restart, Esc stops."));
 update();
 return true;
}

void PlayTestView::stop(){timer_.stop();left_=right_=false;input_={};}

bool PlayTestView::restart(){failures_=0;const bool ok=game_.restart();if(ok){driver_.reset();blueprints_.restart();}update();return ok;}

bool PlayTestView::advance(double seconds,const stage::PlayInput& input){
 blueprints_.tick();
 if(game_.update(seconds,driver_.apply(input,blueprints_.take_commands())))return true;
 // Same policy as the native window: a failed step restarts this stage.
 ++failures_;
 return game_.recover();
}

void PlayTestView::tick(){
 const double seconds=clock_.restart()/1000.0;
 input_.move=double(right_)-double(left_);
 if(!advance(seconds,input_)){stop();Q_EMIT status_changed(tr("Play test stopped: the stage could not be restarted."));}
 input_.attack=input_.shield=input_.heal=false;   // one press each
 update();
}

void PlayTestView::key(int code,bool down){
 switch(code){
  case Qt::Key_Left:case Qt::Key_A:left_=down;break;
  case Qt::Key_Right:case Qt::Key_D:right_=down;break;
  case Qt::Key_Space:case Qt::Key_W:case Qt::Key_Up:input_.jump=down;break;
  case Qt::Key_J:if(down)input_.attack=true;break;
  case Qt::Key_K:if(down)input_.shield=true;break;
  case Qt::Key_L:if(down)input_.heal=true;break;
  case Qt::Key_R:if(down)restart();break;
  case Qt::Key_Escape:if(down)Q_EMIT stop_requested();break;
  default:break;
 }
}
void PlayTestView::keyPressEvent(QKeyEvent* e){if(e->isAutoRepeat())return;key(e->key(),true);e->accept();}
void PlayTestView::keyReleaseEvent(QKeyEvent* e){if(e->isAutoRepeat())return;key(e->key(),false);e->accept();}
void PlayTestView::focusOutEvent(QFocusEvent* e){left_=right_=false;input_={};QWidget::focusOutEvent(e);}

void PlayTestView::paintEvent(QPaintEvent*){
 QPainter p(this);
 p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient sky(0,0,0,height());sky.setColorAt(0,QColor(34,44,86));sky.setColorAt(1,QColor(12,14,30));
 p.fillRect(rect(),sky);
 const double world_h=std::max(1.0,game_.world_h());
 const double scale=height()/(world_h+40);
 const auto& me=game_.player();
 // Camera follows the player, clamped to the stage.
 const double target=me.x*scale-width()*0.5;
 camera_x_=std::clamp(target,-20*scale,std::max(-20*scale,game_.world_w()*scale-width()+20*scale));
 auto map=[&](const scene2d::Bounds& b){
  return QRectF(b.x*scale-camera_x_,(b.y+20)*scale,b.width*scale,b.height*scale);
 };
 static const QColor colors[]={QColor(96,140,80),QColor(230,200,60),QColor(170,110,70),QColor(90,160,210),QColor(150,120,200),QColor(220,70,60)};
 for(const auto& o:game_.stage().objects()){
  if(!o.enabled)continue;
  QColor c=colors[std::min<unsigned>(unsigned(o.kind),5)];
  if(o.kind==stage::ObjectKind::Door&&game_.stage().door_passable(o.visual.id))c.setAlpha(70);
  const QRectF r=map(o.visual.bounds);
  if(o.kind==stage::ObjectKind::Pickup){p.setPen(Qt::NoPen);p.setBrush(c);p.drawEllipse(r);continue;}
  p.setPen(c.lighter(130));p.setBrush(c);p.drawRect(r);
 }
 for(const auto& point:game_.checkpoints()){
  const bool active=point.id==game_.checkpoint();
  const QRectF flag=map({point.x,point.y,4,stage::StagePlay::player_height});
  p.fillRect(flag,active?QColor(120,230,150):QColor(120,130,160));
 }
 p.setPen(Qt::NoPen);
 for(const auto& e:game_.effects().all())if(e.active){
  p.setBrush(QColor(255,210,120,int(255*std::clamp(1-e.age/std::max(e.life,0.01),0.0,1.0))));
  p.drawEllipse(map({e.x,e.y,e.size*3,e.size*3}));
 }
 // Player: flashes while invulnerable after a hit.
 const bool flash=game_.health().invulnerability_remaining()>0&&int(game_.health().invulnerability_remaining()*12)%2;
 if(!flash){
  QColor body=game_.shield_remaining()>0?QColor(120,200,255):QColor(255,130,200);
  const QRectF r=map({me.x,me.y,stage::StagePlay::player_width,stage::StagePlay::player_height});
  p.setBrush(body);p.setPen(body.lighter(140));p.drawRoundedRect(r,3,3);
  p.setBrush(QColor(20,20,40));p.setPen(Qt::NoPen);
  p.drawEllipse(QRectF(r.center().x()+game_.facing()*r.width()*0.18-2,r.top()+r.height()*0.2,4,4));
 }
 if(const double fade=game_.fade();fade>0)p.fillRect(rect(),QColor(0,0,0,int(255*std::clamp(fade,0.0,1.0))));
 // HUD: real state from StagePlay.
 const QString hud=tr("HP %1/%2   Mana %3   Coins %4   Falls %5%6   %7")
  .arg(game_.health().current(),0,'f',0).arg(game_.health().maximum(),0,'f',0).arg(game_.mana(),0,'f',0)
  .arg(game_.coins()).arg(game_.deaths()).arg(game_.has_key()?tr("   Key ✓"):QString())
  .arg(me.grounded?tr("grounded"):tr("airborne"));
 p.fillRect(QRectF(8,8,width()-16,26),QColor(8,10,26,190));
 p.setPen(QColor(225,230,255));p.drawText(QRectF(16,8,width()-32,26),Qt::AlignVCenter|Qt::AlignLeft,hud);
 p.setPen(QColor(160,170,220));
 p.drawText(QRectF(16,8,width()-32,26),Qt::AlignVCenter|Qt::AlignRight,tr("Physics: MTBX bridge (basic)"));
 if(const auto line=app::blueprint_runtime::status_line(blueprints_);!line.empty()){
  const QRectF box(8,38,width()-16,24);
  p.fillRect(box,QColor(8,10,26,190));
  p.setPen(blueprints_.problems().empty()?QColor(190,205,255):QColor(255,140,130));
  p.drawText(box.adjusted(8,0,-8,0),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(QString::fromStdString(line),Qt::ElideRight,width()-32));
 }
 if(!hasFocus()&&running()){
  p.setPen(QColor(251,191,36));
  p.drawText(rect().adjusted(0,0,0,-12),Qt::AlignHCenter|Qt::AlignBottom,tr("Click here to control the player"));
 }
}

}
