#include "fight_view.hpp"
#include <QKeyEvent>
#include <QLinearGradient>
#include <QPainter>
#include <cmath>

namespace mtb::editor {
namespace buttons=fighting::preview_buttons;

FightView::FightView(QWidget* parent):QWidget(parent){
 setFocusPolicy(Qt::StrongFocus);
 setMinimumSize(480,270);
 timer_.setTimerType(Qt::PreciseTimer);
 connect(&timer_,&QTimer::timeout,this,&FightView::tick);
 set_fighters({},tr("Player 1"),{},tr("Player 2"));
 fighting::reset_match(match_,replay_.config);
}

void FightView::set_fighters(const QImage& one,const QString& name1,const QImage& two,const QString& name2){
 sheets_[0]=one.isNull()?QImage(":/editor/ember.png"):one;
 sheets_[1]=two.isNull()?QImage(":/editor/ember.png"):two;
 names_[0]=name1;names_[1]=name2;update();
}

void FightView::set_cpu(int level){cpuLevel_=std::clamp(level,-1,3);}

bool FightView::start_round(){
 replay_=fighting::Replay{};
 replay_.seed=seed_;replay_.cpu[1]=cpuLevel_;
 if(!fighting::reset_match(match_,replay_.config))return false;
 started_=true;pending_=0;clock_.start();lastNs_=0;timer_.start(8);setFocus();
 Q_EMIT status_changed(tr("Round started: %1 vs %2").arg(names_[0],names_[1]));
 update();return true;
}

void FightView::stop(){timer_.stop();held_.clear();}
void FightView::leave(){stop();started_=false;update();}

bool FightView::round_over()const{
 return started_&&const_cast<fighting::MatchState&>(match_).stage.match().roster().round().state()!=fighting::RoundState::Fighting;
}
unsigned FightView::winner()const{
 const auto s=const_cast<fighting::MatchState&>(match_).stage.match().roster().round().state();
 return s==fighting::RoundState::TeamOneWins?1:s==fighting::RoundState::TeamTwoWins?2:0;
}

input::GamepadState FightView::keyboard(unsigned player)const{
 input::GamepadState p;p.connected=true;
 auto down=[&](int k){return held_.count(k)!=0;};
 const bool one=player==1;
 const bool l=down(one?Qt::Key_A:Qt::Key_Left),r=down(one?Qt::Key_D:Qt::Key_Right);
 p.lx=(r?1:0)-(l?1:0);
 if(l)p.buttons|=std::uint32_t(buttons::back);
 if(r)p.buttons|=std::uint32_t(buttons::forward);
 if(down(one?Qt::Key_W:Qt::Key_Up))p.buttons|=std::uint32_t(buttons::up);
 if(down(one?Qt::Key_S:Qt::Key_Down))p.buttons|=std::uint32_t(buttons::down);
 if(down(one?Qt::Key_F:Qt::Key_K))p.buttons|=std::uint32_t(buttons::attack);
 if(down(one?Qt::Key_G:Qt::Key_L))p.buttons|=std::uint32_t(buttons::guard);
 return p;
}

bool FightView::advance(const input::GamepadState& one,const input::GamepadState* two){
 if(!started_)return false;
 const fighting::CpuOpponent cpu{seed_,unsigned(std::max(cpuLevel_,0))};
 const auto p2=two?*two:cpuLevel_>=0?cpu.pad(match_,2):keyboard(2);
 const bool ok=fighting::record_step(match_,replay_,{one,p2});
 if(round_over()){
  timer_.stop();
  Q_EMIT status_changed(tr("K.O. - %1 wins. Press R for a rematch.").arg(names_[winner()==1?0:1]));
 }
 return ok;
}

void FightView::tick(){
 // nsecsElapsed keeps the sub-millisecond remainder (restart() rounds to ms).
 const qint64 now=clock_.nsecsElapsed();
 pending_+=std::min((now-lastNs_)/1e9,0.08);lastNs_=now;
 for(int n=0;n<8&&pending_>=replay_.config.dt&&!round_over();++n){pending_-=replay_.config.dt;advance(keyboard(1));}
 update();
}

void FightView::keyPressEvent(QKeyEvent* e){
 if(e->isAutoRepeat())return;
 if(e->key()==Qt::Key_Escape){Q_EMIT stop_requested();return;}
 if(e->key()==Qt::Key_Return||e->key()==Qt::Key_Enter){if(!started_||round_over())start_round();return;}
 if(e->key()==Qt::Key_R){start_round();return;}
 held_.insert(e->key());
}
void FightView::keyReleaseEvent(QKeyEvent* e){if(!e->isAutoRepeat())held_.erase(e->key());}
void FightView::focusOutEvent(QFocusEvent*){held_.clear();}

void FightView::paintEvent(QPaintEvent*){
 QPainter p(this);
 p.setRenderHint(QPainter::SmoothPixmapTransform);
 const double sx=width()/640.0,floor=height()*.82;
 // Original arena: dusk sky, distant ridge, stone floor with markings.
 QLinearGradient sky(0,0,0,floor);sky.setColorAt(0,QColor(28,32,58));sky.setColorAt(1,QColor(190,110,80));
 p.fillRect(rect(),sky);
 QPolygonF ridge;ridge<<QPointF(0,floor);
 for(int i=0;i<=16;++i)ridge<<QPointF(width()*i/16.0,floor-height()*(.12+.05*std::sin(i*1.7)));
 ridge<<QPointF(width(),floor);p.setPen(Qt::NoPen);p.setBrush(QColor(60,46,70));p.drawPolygon(ridge);
 p.fillRect(QRectF(0,floor,width(),height()-floor),QColor(84,78,74));
 p.setPen(QPen(QColor(120,112,104),2));for(int i=1;i<8;++i)p.drawLine(QPointF(width()*i/8.0,floor),QPointF(width()*i/8.0,height()));
 auto& roster=match_.stage.match().roster();
 // Fighters
 for(unsigned i=0;i<2;++i){
  const auto& b=match_.positions[i];
  const double h=b.height*sx*1.5,cx=(b.x+b.width/2)*sx;
  int cell=0;
  if(match_.stage.match().attacking(i+1))cell=9;
  else if(std::abs(match_.knockback.slide_speed(i+1))>1)cell=19;
  else cell=1+int(std::fmod(b.x/6.0,20.0));
  if(started_&&!round_over()&&std::abs(b.x-(i?500:100))<0.01)cell=0;
  const QRectF src(cell%7*256,cell/7*256,256,256);
  p.save();p.translate(cx,floor);
  if(match_.facing.faces_left(i+1))p.scale(-1,1);
  const auto* hp=roster.active_health(i+1);
  if(hp&&hp->blocking)p.setOpacity(.7);
  p.drawImage(QRectF(-h*.5,-h*.98,h,h),sheets_[i],src);
  p.restore();
  if(overlay_){p.setPen(QPen(Qt::green,1));p.setBrush(Qt::NoBrush);p.drawRect(QRectF(b.x*sx,floor-b.height*sx,b.width*sx,b.height*sx));}
 }
 // Health bars and names
 for(unsigned i=0;i<2;++i){
  const auto* hp=roster.active_health(i+1);
  const double frac=hp?hp->hp/double(replay_.config.hp):0;
  const QRectF bar(i?width()*.55:width()*.05,16,width()*.4,14);
  p.setPen(Qt::NoPen);p.setBrush(QColor(30,30,30,200));p.drawRect(bar);
  p.setBrush(QColor(230,200,60));
  p.drawRect(i?QRectF(bar.right()-bar.width()*frac,bar.top(),bar.width()*frac,bar.height()):QRectF(bar.left(),bar.top(),bar.width()*frac,bar.height()));
  p.setPen(Qt::white);p.drawText(QPointF(bar.left(),bar.bottom()+16),names_[i]+(i&&cpuLevel_>=0?tr(" (CPU %1)").arg(cpuLevel_):QString()));
 }
 p.setPen(Qt::white);
 QFont f=font();f.setPointSize(18);f.setBold(true);p.setFont(f);
 if(!started_)p.drawText(rect(),Qt::AlignCenter,tr("Press Enter to start the round"));
 else if(round_over())p.drawText(rect(),Qt::AlignCenter,tr("K.O.\n%1 wins - R for rematch").arg(names_[winner()==1?0:1]));
}
}
