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

bool PlayTestView::start(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,QString& why){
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
 input_={};left_=right_=false;failures_=0;camera_x_=stride_=0;
 clock_.start();timer_.start(16);
 setFocus(Qt::OtherFocusReason);
 Q_EMIT status_changed(tr("Play test: A/D or arrows move, Space jumps, J attack, K shield, L heal, H helmet, R restart, Esc stops."));
 update();
 return true;
}

void PlayTestView::stop(){timer_.stop();left_=right_=false;input_={};}

bool PlayTestView::restart(){stride_=0;failures_=0;const bool ok=game_.restart();update();return ok;}

bool PlayTestView::advance(double seconds,const stage::PlayInput& input){
 const double x=game_.player().x;
 if(game_.update(seconds,input)){
  const auto& player=game_.player();
  if(player.grounded&&std::abs(player.vx)>=1)
   stride_=std::fmod(stride_+std::abs(player.x-x)/stage::StagePlay::player_height,1.);
  else stride_=0;
  return true;
 }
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

void PlayTestView::set_player(const QImage& sheet){
 custom_=!sheet.isNull();
 showFace_=false;
 ember_=custom_?sheet:QImage(":/editor/ember.png");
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
  case Qt::Key_H:
   if(down&&!custom_){ // open face exists for the built-in Explorer only
    const QImage next(showFace_?":/editor/ember.png":":/editor/ember-face.png");
    if(!next.isNull()){
     showFace_=!showFace_;ember_=next;update();
     if(showFace_)Q_EMIT status_changed(tr("Open face uses the adapted LPS Head by Lee Perry-Smith (CC BY 3.0). See Third-Party Notices for video credits."));
    }
   }
   break;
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
 p.setRenderHint(QPainter::SmoothPixmapTransform);
 const double world_h=std::max(1.0,game_.world_h());
 const double scale=height()/(world_h+40);
 const auto& me=game_.player();
 // Camera follows the player, clamped to the stage.
 const double target=me.x*scale-width()*0.5;
 camera_x_=std::clamp(target,-20*scale,std::max(-20*scale,game_.world_w()*scale-width()+20*scale));
 auto map=[&](const scene2d::Bounds& b){
  return QRectF(b.x*scale-camera_x_,(b.y+20)*scale,b.width*scale,b.height*scale);
 };
 // The background moves more slowly than the collision layer. Crop to fill
 // rather than stretching the landscape on wide or docked windows.
 if(!basin_.isNull()){
  const double zoom=std::max(double(width())/basin_.width(),double(height())/basin_.height())*1.12;
  const QSizeF crop(width()/zoom,height()/zoom);
  const double progress=std::clamp((camera_x_+20*scale)/std::max(1.,(game_.world_w()+40)*scale-width()),0.,1.);
  p.drawImage(rect(),basin_,QRectF((basin_.width()-crop.width())*progress,
              (basin_.height()-crop.height())*.5,crop.width(),crop.height()));
 }else{
  QLinearGradient sky(0,0,0,height());sky.setColorAt(0,QColor(34,44,86));sky.setColorAt(1,QColor(12,14,30));
  p.fillRect(rect(),sky);
 }
 using Kind=stage::ObjectKind;
 static const QColor colors[]={QColor(78,102,120),QColor(255,199,67),QColor(179,103,44),
                                QColor(30,139,186),QColor(129,92,171),QColor(209,48,32)};
 for(const auto& o:game_.stage().objects()){
  if(!o.enabled)continue;
  const QRectF r=map(o.visual.bounds);
  if(!r.adjusted(-24,-24,24,24).intersects(rect()))continue;
  const auto c=colors[std::min<unsigned>(unsigned(o.kind),5)];
  if(o.kind==Kind::Pickup){
   QRadialGradient gold(r.center()-QPointF(.17*r.width(),.23*r.height()),.76*r.width());
   gold.setColorAt(0,Qt::white);gold.setColorAt(.34,QColor(255,228,133));gold.setColorAt(.79,c);
   gold.setColorAt(1,QColor(168,76,12));
   p.setPen(Qt::NoPen);p.setBrush(QColor(255,201,42,55));
   p.drawEllipse(r.adjusted(-4,-4,4,4));
   p.setPen(QPen(QColor(130,63,17),1));p.setBrush(gold);p.drawEllipse(r);
   p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(255,246,178),1.4));
   p.drawEllipse(r.center(),r.width()*.32,r.height()*.32);
   continue;
  }
  p.save();
  if(o.kind==Kind::Door&&game_.stage().door_passable(o.visual.id))p.setOpacity(.27);
  const double lip=std::min(4.*scale,r.height()*.22);
  QLinearGradient panel(0,r.top(),0,r.bottom());
  panel.setColorAt(0,c.lighter(150));panel.setColorAt(.18,c);panel.setColorAt(.24,c.darker(142));
  panel.setColorAt(.9,c.darker(210));panel.setColorAt(1,c.darker(265));
  p.fillRect(r.adjusted(0,0,0,std::min(4.,r.height()*.16)),QColor(31,30,38,70));
  p.fillRect(r,panel);
  p.setClipRect(r);
  p.setPen(Qt::NoPen);
  const double pitch=std::max(12.,scale*56);
  const double start=r.left()+std::floor(std::max(0.,-r.left())/pitch)*pitch;
  for(double x=start;x<std::min(r.right(),double(width()));x+=pitch){
   p.fillRect(QRectF(x,r.top(),2,r.height()),QColor(12,20,28,170));
   p.fillRect(QRectF(x+2,r.top(),1,r.height()),QColor(220,230,231,96));
   if(o.kind==Kind::Hazard){
    p.setPen(QPen(QColor(255,174,46),pitch*.09));
    for(int j=0;j<4;++j)p.drawLine(QPointF(x+j*pitch/4,r.top()),QPointF(x+(j+.6)*pitch/4,r.bottom()));
   }else if(r.height()>14){
    if(r.height()>26&&pitch>32){
     p.setPen(QPen(QColor(10,17,24,170),pitch*.038));
     for(int j=0;j<5;++j){
      const double dx=x+pitch*(.33+j*.08);
      p.drawLine(QPointF(dx,r.top()+.52*r.height()),QPointF(dx-pitch*.065,r.top()+.77*r.height()));
     }
    }
    p.setPen(Qt::NoPen);p.setBrush(QColor(14,22,28));
    p.drawEllipse(QPointF(x+7,r.top()+lip+6),2,2);
    p.setBrush(QColor(165,180,191));p.drawEllipse(QPointF(x+7,r.top()+lip+5.5),1,1);
   }
  }
  p.fillRect(QRectF(r.left(),r.top(),r.width(),lip),c.lighter(164));
  p.fillRect(QRectF(r.left(),r.top(),r.width(),1),QColor(255,243,213,220));
  p.restore();
 }
 for(const auto& point:game_.checkpoints()){
  const bool active=point.id==game_.checkpoint();
  const QRectF flag=map({point.x,point.y,4,stage::StagePlay::player_height});
  const QColor lamp=active?QColor(91,255,177):QColor(182,199,212);
  p.fillRect(flag,QColor(37,52,65));
  p.fillRect(QRectF(flag.left(),flag.top(),flag.width()*.32,flag.height()),QColor(180,200,208));
  p.setPen(QPen(QColor(33,46,51),1.5));p.setBrush(lamp);
  const QPointF tip=flag.topRight();
  p.drawPolygon(QPolygonF{tip,tip+QPointF(17*scale,6*scale),tip+QPointF(0,12*scale)});
  p.fillRect(QRectF(flag.left()-2*scale,flag.bottom()-5*scale,8*scale,5*scale),QColor(35,48,60));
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
  if(ember_.isNull()){
   p.setBrush(body);p.setPen(body.lighter(140));p.drawRoundedRect(r,3,3);
   p.setBrush(QColor(20,20,40));p.setPen(Qt::NoPen);
   p.drawEllipse(QRectF(r.center().x()+game_.facing()*r.width()*0.18-2,r.top()+r.height()*0.2,4,4));
  }else{
   // Cell 0 is idle. The remaining cells cover one full running stride.
   // Rising and falling hold the corresponding airborne poses.
   const int frame=!me.grounded?(me.vy<0?9:19):std::abs(me.vx)<1?0:1+int(stride_*20);
   const double h=r.height()/.96;
   p.save();
   p.translate(r.center().x(),r.bottom());
   p.scale(game_.facing()<0?-1:1,1);
   p.setPen(Qt::NoPen);
   if(me.grounded){
    p.setBrush(QColor(10,15,23,98));
    p.drawEllipse(QPointF(0,0),r.width()*.64,h*.036);
   }
   p.drawImage(QRectF(-h*.5,-h*.98,h,h),ember_,QRectF(frame%7*256,frame/7*256,256,256));
   if(game_.shield_remaining()>0){
    QRadialGradient field(0,-h*.48,h*.59);
    field.setColorAt(0,QColor(59,161,255,8));field.setColorAt(.76,QColor(37,164,253,50));
    field.setColorAt(1,QColor(145,235,255,160));
    p.setPen(QPen(QColor(166,242,255),1.6));p.setBrush(field);
    p.drawEllipse(QPointF(0,-h*.48),h*.58,h*.58);
   }
   p.restore();
  }
 }
 if(const double fade=game_.fade();fade>0)p.fillRect(rect(),QColor(0,0,0,int(255*std::clamp(fade,0.0,1.0))));
 // Keep status legible in narrow editor docks and away from the play area.
 p.save();
 const double unit=std::min(1.25,width()/452.);
 p.scale(unit,unit);
 const double right=width()/unit;
 QFont label=font();label.setPixelSize(12);label.setWeight(QFont::DemiBold);
 p.setFont(label);p.setPen(Qt::NoPen);p.setBrush(QColor(11,22,33,222));
 p.drawRoundedRect(QRectF(12,12,218,56),7,7);
 p.drawRoundedRect(QRectF(right-178,12,166,56),7,7);
 auto meter=[&](int y,const QString& name,double value,double limit,QColor tint){
  p.setPen(tint);p.drawText(QRect(24,y,42,20),Qt::AlignVCenter|Qt::AlignLeft,name);
  p.fillRect(QRectF(68,y+7,88,6),QColor(69,79,93));
  p.fillRect(QRectF(68,y+7,88*std::clamp(value/std::max(1.,limit),0.,1.),6),tint);
  p.setPen(Qt::white);
  p.drawText(QRect(158,y,62,20),Qt::AlignVCenter|Qt::AlignRight,QStringLiteral("%1/%2").arg(value,0,'f',0).arg(limit,0,'f',0));
 };
 meter(18,tr("HP"),game_.health().current(),game_.health().maximum(),QColor(123,231,183));
 meter(42,tr("Mana"),game_.mana(),100,QColor(122,196,255));
 p.setPen(QColor(255,209,106));
 p.drawText(QRectF(right-166,18,144,20),Qt::AlignVCenter|Qt::AlignLeft,tr("Coins  %1").arg(game_.coins()));
 p.setPen(Qt::white);
 p.drawText(QRectF(right-166,18,142,20),Qt::AlignVCenter|Qt::AlignRight,tr("Falls  %1").arg(game_.deaths()));
 p.setPen(QColor(186,206,224));
 p.drawText(QRectF(right-166,42,142,20),Qt::AlignVCenter|Qt::AlignLeft,me.grounded?tr("Grounded"):tr("Airborne"));
 if(game_.has_key())p.drawText(QRectF(right-166,42,142,20),Qt::AlignVCenter|Qt::AlignRight,tr("Key ✓"));
 p.restore();
 if(hasFocus()&&width()>=600){
  const auto physics=tr("Physics: MTBX bridge (basic)");
  const int w=fontMetrics().horizontalAdvance(physics)+20;
  p.fillRect(QRect(width()-w-8,height()-30,w,22),QColor(11,22,33,200));
  p.setPen(QColor(221,229,236));
  p.drawText(QRect(width()-w-8,height()-30,w,22),Qt::AlignCenter,physics);
 }
 if(!hasFocus()&&running()){
  p.setPen(QColor(251,191,36));
  p.drawText(rect().adjusted(0,0,0,-12),Qt::AlignHCenter|Qt::AlignBottom,tr("Click here to control the player"));
 }
}

}
