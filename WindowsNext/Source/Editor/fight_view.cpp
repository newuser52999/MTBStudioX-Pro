#include "fight_view.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include "fight_arena.hpp"
#include <QJsonArray>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLinearGradient>
#include <QPainter>
#include <cmath>

namespace mtb::editor {
namespace buttons=fighting::preview_buttons;
namespace {
// Menu and pause keys can't be bound to actions (they would never reach play).
bool reserved_key(int key){return key==Qt::Key_Escape||key==Qt::Key_P||key==Qt::Key_Return||key==Qt::Key_Enter||key==Qt::Key_Backspace;}
bool real_key(int key){return key>0&&(key<0x7f||(key>=Qt::Key_Escape&&key<=Qt::Key_Direction_R));}
bool single_bit(double v){if(!(v>=1&&v<=double(0x80000000u))||v!=std::floor(v))return false;const auto u=std::uint32_t(v);return (u&(u-1))==0;}
const char* action_names[]={"left","right","up","down","attack","guard"};
const int default_keys[2][FightView::ActionCount]={{Qt::Key_A,Qt::Key_D,Qt::Key_W,Qt::Key_S,Qt::Key_F,Qt::Key_G},
                                                   {Qt::Key_Left,Qt::Key_Right,Qt::Key_Up,Qt::Key_Down,Qt::Key_K,Qt::Key_L}};
// Controller defaults (XInput / SDL layout): d-pad, A attacks, X guards.
const std::uint32_t default_pad[FightView::ActionCount]={0x4,0x8,0x1,0x2,0x1000,0x4000};
QStringList option_lines(int seconds,int need,int cpu){
 return {QObject::tr("Versus CPU"),QObject::tr("Versus player 2"),
  QObject::tr("CPU level: %1").arg(cpu),
  QObject::tr("Round time: %1").arg(seconds?QString::number(seconds)+"s":QObject::tr("none")),
  QObject::tr("Rounds: best of %1").arg(2*need-1),QObject::tr("Controls")};
}
}

const std::vector<ArenaEntry>& FightView::builtin_arenas(){
 static const std::vector<ArenaEntry> list{
  {"dusk",QObject::tr("Dusk Ridge"),QColor(28,32,58),QColor(190,110,80),QColor(60,46,70),QColor(84,78,74)},
  {"night",QObject::tr("Night Harbour"),QColor(6,10,26),QColor(30,52,96),QColor(18,26,44),QColor(46,50,58)},
  {"dawn",QObject::tr("Dawn Terrace"),QColor(120,160,210),QColor(250,210,160),QColor(110,140,120),QColor(150,128,100)}};
 return list;
}

FightView::FightView(QWidget* parent):QWidget(parent){
 setFocusPolicy(Qt::StrongFocus);
 setMinimumSize(480,270);
 timer_.setTimerType(Qt::PreciseTimer);
 connect(&timer_,&QTimer::timeout,this,&FightView::tick);
 for(int p=0;p<2;++p)for(int a=0;a<ActionCount;++a){keys_[p][a]=default_keys[p][a];padButtons_[p][a]=default_pad[a];}
 arenaList_=builtin_arenas();
 set_roster({});
 fighting::start_bout(bout_,config_,rules_);
}

int FightView::set_stage_layers(const stage::StageConfig& config){
 // Reuse the loaded layers when nothing changed (review: reloading 64 images
 // on every fight test and export).
 QByteArray key;
 for(const auto& l:config.layers){const QString f=QString::fromStdWString(l.path);const QFileInfo info(f);
  key+=f.toUtf8()+'|'+QByteArray::number(l.depth,'g',17)+'|'+QByteArray::number(l.x,'g',17)+'|'+QByteArray::number(l.y,'g',17)+'|'+char('0'+l.visible)+'|'
   +QByteArray::number(info.size())+'|'+QByteArray::number(info.lastModified().toMSecsSinceEpoch())+'\n';}
 if(key==stageKey_){update();return int(stageImages_.size());}
 stageKey_=key;stageSkipped_=0;
 stageBg_=stage::Background{};stageImages_.clear();stageOpaqueTop_.clear();stageTiles_.clear();stageBuffer_=QImage();
 qint64 budget=qint64(stage_memory_budget);
 for(const auto& l:config.layers){
  if(l.path.empty())continue;
  // Sizes are checked before decoding: at most 8192 x 4096 per layer and
  // stage_memory_budget bytes in total (review: up to ~16 GB otherwise).
  QImageReader reader(QString::fromStdWString(l.path));
  const QSize sz=reader.size();
  const qint64 bytes=qint64(sz.width())*sz.height()*4;
  if(!sz.isValid()||sz.width()>8192||sz.height()>4096||bytes>budget){++stageSkipped_;continue;}
  QImage img=reader.read();
  if(img.isNull()){++stageSkipped_;continue;}
  budget-=bytes;
  img=img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  int top=img.height();
  for(int y=img.height()-1;y>=0;--y){
   const QRgb* row=reinterpret_cast<const QRgb*>(img.constScanLine(y));bool solid=true;
   for(int x=0;x<img.width()&&solid;++x)solid=qAlpha(row[x])==255;
   if(!solid)break;top=y;
  }
  const std::uint64_t key=stageImages_.size()+1; // texture id = index + 1
  if(!stageBg_.add({{key,l.depth,l.x,l.y,l.visible},key,std::uint32_t(img.width()),std::uint32_t(img.height())}))continue;
  const int tw=(img.width()+stage_tile-1)/stage_tile,th=(img.height()+stage_tile-1)/stage_tile;
  std::vector<std::uint8_t> tiles(std::size_t(tw*th),0);
  for(int y=0;y<img.height();++y){
   const QRgb* row=reinterpret_cast<const QRgb*>(img.constScanLine(y));
   for(int tx=0;tx<tw;++tx){
    auto& t=tiles[std::size_t((y/stage_tile)*tw+tx)];
    bool any=false,all=true;
    for(int x=tx*stage_tile,e=std::min(img.width(),x+stage_tile);x<e;++x){const int a=qAlpha(row[x]);any|=a!=0;all&=a==255;}
    // First row of a tile decides the start state; later rows can only lower "solid".
    if(y%stage_tile==0)t=all?2:any?1:0;
    else if(t==2&&!all)t=1;
    else if(t==0&&any)t=1;
   }
  }
  stageImages_.push_back(img);stageOpaqueTop_.push_back(top);stageTiles_.push_back(std::move(tiles));
 }
 arenaList_=builtin_arenas();
 if(!stageImages_.empty())arenaList_.push_back({"stage",tr("Stage Studio arena (%1 layers)").arg(stageImages_.size()),{},{},{},{}});
 arena_=std::min(arena_,int(arenaList_.size())-1);
 update();
 return int(stageImages_.size());
}

// Composites the layers at the art's resolution (1920 x 1080 logical), back
// to front through Core's projection, at whole-pixel positions. Rows that a
// later layer covers with solid pixels across the whole view are not drawn
// (exact: those pixels can't show).
void FightView::composite_stage(double camera)const{
 const QSize art(int(arena::logical_width),int(arena::logical_height));
 if(stageBuffer_.size()!=art)stageBuffer_=QImage(art,QImage::Format_ARGB32_Premultiplied);
 stageBuffer_.fill(Qt::transparent);
 const auto cmds=stageBg_.commands({camera,0},1.0);
 struct Placed{std::size_t image;int x,y,w,h,solidFrom;bool full;};
 std::vector<Placed> placed;placed.reserve(cmds.size());
 for(const auto& cmd:cmds){
  const auto i=std::size_t(cmd.texture_id-1);if(i>=stageImages_.size())continue;
  const auto& d=cmd.sprite.bounds;
  const int x=int(std::lround(d.x)),y=int(std::lround(d.y));
  const int w=stageImages_[i].width(),h=stageImages_[i].height();
  // Covers the rows below solidFrom only if it reaches the bottom (review fix).
  placed.push_back({i,x,y,w,h,y+stageOpaqueTop_[i],x<=0&&x+w>=art.width()&&stageOpaqueTop_[i]<h&&y+h>=art.height()});
 }
 // Lowest visible row for each layer: the highest solid start of any later full-width layer.
 std::vector<int> limit(placed.size(),art.height());
 int cover=art.height();
 for(std::size_t k=placed.size();k-->0;){limit[k]=cover;if(placed[k].full)cover=std::min(cover,std::max(0,placed[k].solidFrom));}
 QPainter p(&stageBuffer_);
 for(std::size_t k=0;k<placed.size();++k){
  const auto& l=placed[k];
  const int top=std::max(0,l.y),bottom=std::min({art.height(),l.y+l.h,limit[k]});
  const int left=std::max(0,l.x),right=std::min(art.width(),l.x+l.w);
  if(bottom<=top||right<=left)continue;
  // Tile runs: empty ones skipped, solid ones copied, the rest blended.
  const auto& tiles=stageTiles_[l.image];const int tw=(l.w+stage_tile-1)/stage_tile;
  const int ty0=(top-l.y)/stage_tile,ty1=(bottom-l.y-1)/stage_tile;
  const int tx0=(left-l.x)/stage_tile,tx1=(right-l.x-1)/stage_tile;
  for(int ty=ty0;ty<=ty1;++ty){
   const int sy0=std::max(ty*stage_tile,top-l.y),sy1=std::min((ty+1)*stage_tile,bottom-l.y);
   for(int tx=tx0;tx<=tx1;){
    const std::uint8_t kind=tiles[std::size_t(ty*tw+tx)];int end=tx;
    while(end+1<=tx1&&tiles[std::size_t(ty*tw+end+1)]==kind)++end;
    if(kind){
     const int sx0=std::max(tx*stage_tile,left-l.x),sx1=std::min((end+1)*stage_tile,right-l.x);
     p.setCompositionMode(kind==2?QPainter::CompositionMode_Source:QPainter::CompositionMode_SourceOver);
     p.drawImage(QPoint(l.x+sx0,l.y+sy0),stageImages_[l.image],QRect(sx0,sy0,sx1-sx0,sy1-sy0));
    }
    tx=end+1;
   }
  }
 }
}

QImage FightView::stage_reference(double camera)const{
 QImage out(int(arena::logical_width),int(arena::logical_height),QImage::Format_ARGB32_Premultiplied);out.fill(Qt::transparent);
 QPainter p(&out);
 for(const auto& cmd:stageBg_.commands({camera,0},1.0)){
  const auto i=std::size_t(cmd.texture_id-1);if(i>=stageImages_.size())continue;
  p.drawImage(QPoint(int(std::lround(cmd.sprite.bounds.x)),int(std::lround(cmd.sprite.bounds.y))),stageImages_[i]);
 }
 return out;
}

// The zoom-1 composite scaled by v.zoom about the floor line: the same as
// projecting every layer with that zoom (the projection is linear).
void FightView::draw_stage_buffer(QPainter& p,QSize size,const arena::View& v)const{
 const double fy=arena::floor_y,w=arena::logical_width/v.zoom,h=arena::logical_height/v.zoom;
 p.drawImage(QRectF(0,0,size.width(),size.height()),stageBuffer_,QRectF(0,fy-fy/v.zoom,w,h));
}

QImage FightView::stage_image(QSize size,const arena::View& v)const{
 composite_stage(v.camera);
 if(size==stageBuffer_.size()&&v.zoom==1)return stageBuffer_.copy();
 QImage out(size,QImage::Format_ARGB32_Premultiplied);out.fill(Qt::transparent);
 {QPainter p(&out);p.setRenderHint(QPainter::SmoothPixmapTransform);draw_stage_buffer(p,size,v);}
 return out;
}

arena::View FightView::stage_view()const{
 if(viewOverride_)return *viewOverride_;
 const auto p=drawn_positions();
 return arena::view_for(p[0].x+p[0].width/2,p[1].x+p[1].width/2);
}

void FightView::set_roster(const std::vector<FighterEntry>& fighters){
 roster_=fighters;rims_.clear();
 if(roster_.empty())roster_.push_back({"explorer",tr("Explorer"),{}});
 for(auto& f:roster_)if(f.sheet.isNull())f.sheet=QImage(":/editor/ember.png");
 for(auto& p:pick_)p=std::clamp(p,0,int(roster_.size())-1);
 update();
}

QString FightView::name(unsigned player)const{return player>=1&&player<=2?roster_[std::size_t(pick_[player-1])].name:QString();}
QString FightView::fighter_id(unsigned player)const{return player>=1&&player<=2?roster_[std::size_t(pick_[player-1])].id:QString();}

QJsonObject FightView::settings()const{
 QJsonObject keys;
 for(int p=0;p<2;++p){QJsonObject k,b;for(int a=0;a<ActionCount;++a){k[action_names[a]]=keys_[p][a];b[action_names[a]]=double(padButtons_[p][a]);}
  keys[QString("p%1").arg(p+1)]=k;keys[QString("pad%1").arg(p+1)]=b;}
 return {{"p1",fighter_id(1)},{"p2",fighter_id(2)},{"arena",arena_id()},{"cpu",cpuLevel_},
         {"seconds",int(rules_.round_seconds)},{"need",int(rules_.rounds_to_win)},{"controls",keys}};
}

void FightView::apply_settings(const QJsonObject& o){
 auto find=[&](const QString& id,int fallback){for(std::size_t i=0;i<roster_.size();++i)if(roster_[i].id==id)return int(i);return fallback;};
 pick_[0]=find(o.value("p1").toString(),pick_[0]);pick_[1]=find(o.value("p2").toString(),pick_[1]);
 for(std::size_t i=0;i<arenaList_.size();++i)if(arenaList_[i].id==o.value("arena").toString())arena_=int(i);
 if(o.contains("cpu"))set_cpu(o.value("cpu").toInt());
 const int s=o.value("seconds").toInt(int(rules_.round_seconds)),n=o.value("need").toInt(int(rules_.rounds_to_win));
 if(s==0||s==30||s==60||s==99)rules_.round_seconds=unsigned(s);
 if(n>=1&&n<=3){rules_.rounds_to_win=unsigned(n);rules_.max_rounds=unsigned(2*n+1);}
 const auto controls=o.value("controls").toObject();
 for(int p=0;p<2;++p){
  const auto k=controls.value(QString("p%1").arg(p+1)).toObject(),b=controls.value(QString("pad%1").arg(p+1)).toObject();
  for(int a=0;a<ActionCount;++a){
   const int key=k.value(action_names[a]).toInt(0);if(real_key(key)&&!reserved_key(key))keys_[p][a]=key;
   const double bit=b.value(action_names[a]).toDouble(0);if(single_bit(bit))padButtons_[p][a]=std::uint32_t(bit);
  }
 }
 // Review: saved keys may clash (one edited by hand, or an old default). The
 // first binding keeps a key; a later one goes back to its default when that
 // is free, otherwise to any unused key.
 std::set<int> used;
 for(int p=0;p<2;++p)for(int a=0;a<ActionCount;++a){
  int& k=keys_[p][a];
  if(!used.count(k)){used.insert(k);continue;}
  int pick=default_keys[p][a];
  if(used.count(pick))for(int c=Qt::Key_0;c<=Qt::Key_Z;++c)if(!used.count(c)&&!reserved_key(c)){pick=c;break;}
  k=pick;used.insert(k);
 }
 update();
}

void FightView::open(){screen_=Screen::Title;menu_=0;clock_.start();lastNs_=0;timer_.start(8);setFocus();update();
 Q_EMIT status_changed(tr("Fight: choose a mode (arrows, Enter)"));}
void FightView::stop(){timer_.stop();held_.clear();}
void FightView::leave(){stop();screen_=Screen::Title;menu_=0;update();}
void FightView::set_pad(unsigned player,const input::GamepadState& pad){if(player>=1&&player<=2)pads_[player-1]=pad;}

input::GamepadState FightView::resolved(unsigned player)const{
 input::GamepadState p;p.connected=true;
 if(player<1||player>2)return p;
 const unsigned i=player-1;
 auto act=[&](Action a){return held_.count(keys_[i][a])!=0||(pads_[i].connected&&(pads_[i].buttons&padButtons_[i][a])!=0);};
 double axis=(act(Right)?1:0)-(act(Left)?1:0);
 if(pads_[i].connected&&std::isfinite(pads_[i].lx)&&std::abs(pads_[i].lx)>0.3&&axis==0)axis=std::clamp(pads_[i].lx,-1.0,1.0);
 p.lx=axis;
 if(axis<0)p.buttons|=std::uint32_t(buttons::back);
 if(axis>0)p.buttons|=std::uint32_t(buttons::forward);
 if(act(Up))p.buttons|=std::uint32_t(buttons::up);
 if(act(Down))p.buttons|=std::uint32_t(buttons::down);
 if(act(Attack))p.buttons|=std::uint32_t(buttons::attack);
 if(act(Guard))p.buttons|=std::uint32_t(buttons::guard);
 return p;
}

void FightView::start_bout(){
 replay_=fighting::Replay{};
 replay_.bout=true;replay_.rules=rules_;replay_.seed=seed_;replay_.cpu[1]=versus_?-1:cpuLevel_;
 replay_.fighter[0]=fighter_id(1).toStdString();replay_.fighter[1]=fighter_id(2).toStdString();replay_.arena=arena_id().toStdString();
 for(auto& f:replay_.fighter)if(!fighting::valid_replay_id(f))f="fighter";
 fighting::start_bout(bout_,config_,rules_);
 screen_=Screen::Bout;pending_=0;prev_=bout_.match.positions;blend_=1;
 Q_EMIT status_changed(tr("%1 vs %2 - %3").arg(name(1),name(2),arenaList_[std::size_t(arena_)].name));
}

bool FightView::advance(){
 if(screen_!=Screen::Bout)return false;
 const fighting::CpuOpponent cpu{seed_,unsigned(std::max(cpuLevel_,0))};
 const auto p2=versus_?resolved(2):cpu.pad(bout_.match,2);
 prev_=bout_.match.positions;
 const bool ok=fighting::record_bout_step(bout_,replay_,{resolved(1),p2});
 blend_=1; // stepped by hand: draw this step (pump() sets the blend)
 if(bout_.phase==fighting::BoutPhase::Finished){
  screen_=Screen::Results;menu_=0;
  Q_EMIT status_changed(bout_.bout_winner?tr("%1 wins the bout %2-%3").arg(name(bout_.bout_winner)).arg(bout_.wins[0]).arg(bout_.wins[1]):tr("Drawn bout"));
  Q_EMIT bout_finished();
 }
 return ok;
}

bool FightView::load_replay(const fighting::Replay& r){
 if(!r.bout)return false;
 auto find=[&](const std::string& id){for(std::size_t i=0;i<roster_.size();++i)if(roster_[i].id.toStdString()==id)return int(i);return -1;};
 const int a=find(r.fighter[0]),b=find(r.fighter[1]);
 if(a<0||b<0)return false;
 int arena=r.arena.empty()?arena_:-1;
 for(std::size_t i=0;i<arenaList_.size();++i)if(arenaList_[i].id.toStdString()==r.arena)arena=int(i);
 if(arena<0)return false; // the replay's arena isn't here (review fix: no silent fallback)
 pick_={{a,b}};arena_=arena;
 set_cpu(r.cpu[1]); // -1: two players (HUD shows no CPU label)
 source_=r;playback_=0;playing_back_=true;stop();
 if(!fighting::start_bout(bout_,r.config,r.rules))return false;
 screen_=Screen::Bout;prev_=bout_.match.positions;blend_=1;
 return true;
}
bool FightView::playback_step(){
 if(!playing_back_||playback_>=source_.steps.size())return false;
 prev_=bout_.match.positions;
 fighting::step_bout(bout_,source_.steps[playback_].pads,source_.config);
 ++playback_;blend_=1;
 return true;
}

void FightView::tick(){
 const qint64 now=clock_.nsecsElapsed();
 pump((now-lastNs_)/1e9);lastNs_=now;
 update();
}

void FightView::pump(double seconds){
 if(screen_==Screen::Paused)return; // review fix: no jump when pausing, no catch-up burst on resume
 pending_+=std::clamp(seconds,0.0,0.08);
 for(int n=0;n<8&&pending_>=config_.dt&&screen_==Screen::Bout;++n){pending_-=config_.dt;advance();}
 if(screen_!=Screen::Bout)pending_=0;
 blend_=screen_==Screen::Bout&&config_.dt>0?std::clamp(pending_/config_.dt,0.0,1.0):1.0;
}

std::array<scene2d::Bounds,2> FightView::drawn_positions()const{
 auto out=bout_.match.positions;
 if(!interp_||blend_>=1)return out;
 for(std::size_t i=0;i<2;++i){
  const auto& a=prev_[i];const auto& b=bout_.match.positions[i];
  // A jump of more than 40 units in one step is a reset (new round), not motion.
  if(std::abs(b.x-a.x)>40||std::abs(b.y-a.y)>40)continue;
  out[i].x=a.x+(b.x-a.x)*blend_;out[i].y=a.y+(b.y-a.y)*blend_;
 }
 return out;
}

void FightView::menu_key(int key){
 const bool up=key==Qt::Key_Up||key==Qt::Key_W,down=key==Qt::Key_Down||key==Qt::Key_S;
 const bool left=key==Qt::Key_Left||key==Qt::Key_A,right=key==Qt::Key_Right||key==Qt::Key_D;
 const bool enter=key==Qt::Key_Return||key==Qt::Key_Enter,back=key==Qt::Key_Escape||key==Qt::Key_Backspace;
 switch(screen_){
 case Screen::Title:{
  const int items=6;
  if(up)menu_=(menu_+items-1)%items;
  if(down)menu_=(menu_+1)%items;
  if(back){Q_EMIT stop_requested();return;}
  if(menu_==2&&(left||right||enter))set_cpu((cpuLevel_+(left?3:1))%4);
  if(menu_==3&&(left||right||enter)){const int opts[]={30,60,99,0};int i=0;while(i<4&&opts[i]!=int(rules_.round_seconds))++i;rules_.round_seconds=unsigned(opts[(i+(left?3:1))%4]);}
  if(menu_==4&&(left||right||enter)){rules_.rounds_to_win=rules_.rounds_to_win%3+1;rules_.max_rounds=2*rules_.rounds_to_win+1;}
  if(enter&&menu_<=1){
   versus_=menu_==1;
   screen_=Screen::Select;selecting_=0;
   const int n=int(roster_.size());
   if(n>1&&pick_[1]==pick_[0])pick_[1]=(pick_[0]+1)%n; // show the real opponent from the start
  }
  if(enter&&menu_==5){screen_=Screen::Controls;menu_=0;remapping_=-1;}
  if(menu_>=2&&menu_<=4&&(left||right||enter))Q_EMIT settings_changed();
  break;}
 case Screen::Controls:{
  const int items=2*ActionCount+1;
  if(remapping_>=0){
   if(key==Qt::Key_Escape||key==Qt::Key_Backspace){remapping_=-1;break;}          // cancel
   if(reserved_key(key)){Q_EMIT status_changed(tr("That key is used by the menus; choose another."));break;}
   if(!real_key(key)){Q_EMIT status_changed(tr("That key can't be used for fighting; choose a letter, digit, arrow or other plain key."));break;}
   auto& slot=keys_[std::size_t(remapping_/ActionCount)][std::size_t(remapping_%ActionCount)];
   // A key already bound elsewhere swaps with this action, so none is lost.
   for(auto& pl:keys_)for(auto& k:pl)if(k==key&&&k!=&slot)k=slot;
   slot=key;remapping_=-1;Q_EMIT settings_changed();break;
  }
  if(up)menu_=(menu_+items-1)%items;
  if(down)menu_=(menu_+1)%items;
  if(back||(enter&&menu_==items-1)){screen_=Screen::Title;menu_=5;break;}
  if(enter)remapping_=menu_;
  break;}
 case Screen::Select:{
  const int n=int(roster_.size());
  if(left)pick_[std::size_t(selecting_)]=(pick_[std::size_t(selecting_)]+n-1)%n;
  if(right)pick_[std::size_t(selecting_)]=(pick_[std::size_t(selecting_)]+1)%n;
  if(back){screen_=Screen::Title;break;}
  if(enter){if(selecting_==0&&versus_)selecting_=1;else{if(!versus_&&n>1&&pick_[1]==pick_[0])pick_[1]=(pick_[0]+1)%n;screen_=Screen::Arena;}Q_EMIT settings_changed();}
  break;}
 case Screen::Arena:{
  const int n=int(arenaList_.size());
  if(left)arena_=(arena_+n-1)%n;
  if(right)arena_=(arena_+1)%n;
  if(back){screen_=Screen::Select;selecting_=0;break;}
  if(enter){Q_EMIT settings_changed();start_bout();}
  break;}
 case Screen::Paused:{
  if(up)menu_=(menu_+2)%3;
  if(down)menu_=(menu_+1)%3;
  if(key==Qt::Key_P||back){screen_=Screen::Bout;break;}
  if(enter){if(menu_==0)screen_=Screen::Bout;else if(menu_==1)start_bout();else{screen_=Screen::Title;menu_=0;}}
  break;}
 case Screen::Results:{
  if(up||down)menu_=1-menu_;
  if(back){screen_=Screen::Title;menu_=0;break;}
  if(enter){if(menu_==0)start_bout();else{screen_=Screen::Title;menu_=0;}}
  break;}
 case Screen::Bout:break;
 }
}

void FightView::keyPressEvent(QKeyEvent* e){
 if(e->isAutoRepeat())return;
 if(screen_==Screen::Bout){
  if(e->key()==Qt::Key_P||e->key()==Qt::Key_Escape){screen_=Screen::Paused;menu_=0;held_.clear();update();return;}
  held_.insert(e->key());return;
 }
 menu_key(e->key());update();
}
void FightView::keyReleaseEvent(QKeyEvent* e){if(!e->isAutoRepeat())held_.erase(e->key());}
void FightView::focusOutEvent(QFocusEvent*){held_.clear();if(screen_==Screen::Bout&&running()){screen_=Screen::Paused;menu_=0;update();}} // a lost window pauses

void FightView::draw_arena(QPainter& p){
 if(arenaHidden_)return;
 if(arena_id()=="stage"&&!stageImages_.empty()){
  // Core's projection (depth 0 still, depth 1 tracks the camera) in the
  // 1920 x 1080 logical space, scaled to the view.
  p.fillRect(rect(),Qt::black);
  const auto v=stage_view();
  composite_stage(v.camera);
  draw_stage_buffer(p,size(),v); // one scale to the view (art is 1920 x 1080)
  return;
 }
 const auto& a=arenaList_[std::size_t(arena_)];
 const double floor=height()*.82;
 QLinearGradient sky(0,0,0,floor);sky.setColorAt(0,a.sky);sky.setColorAt(1,a.horizon);
 p.fillRect(rect(),sky);
 QPolygonF ridge;ridge<<QPointF(0,floor);
 for(int i=0;i<=16;++i)ridge<<QPointF(width()*i/16.0,floor-height()*(.12+.05*std::sin(i*1.7+arena_)));
 ridge<<QPointF(width(),floor);p.setPen(Qt::NoPen);p.setBrush(a.ridge);p.drawPolygon(ridge);
 p.fillRect(QRectF(0,floor,width(),height()-floor),a.floor);
 p.setPen(QPen(a.floor.lighter(140),2));for(int i=1;i<8;++i)p.drawLine(QPointF(width()*i/8.0,floor),QPointF(width()*i/8.0,height()));
}

const QImage& FightView::rim_for(int pick,int cell)const{
 const quint64 key=(quint64(unsigned(pick))<<32)|unsigned(cell);
 auto found=rims_.find(key);if(found!=rims_.end())return found->second;
 const QImage cellImage=roster_[std::size_t(pick)].sheet.copy(cell%7*256,cell/7*256,256,256).convertToFormat(QImage::Format_ARGB32_Premultiplied);
 QImage rim(256+2*rim_pad,256+2*rim_pad,QImage::Format_ARGB32_Premultiplied);rim.fill(Qt::transparent);
 {QPainter q(&rim);
  for(int dy=-rim_pad;dy<=rim_pad;++dy)for(int dx=-rim_pad;dx<=rim_pad;++dx)if(dx*dx+dy*dy<=rim_pad*rim_pad)q.drawImage(rim_pad+dx,rim_pad+dy,cellImage);
  q.setCompositionMode(QPainter::CompositionMode_SourceIn);q.fillRect(rim.rect(),QColor(255,236,210));}
 return rims_.emplace(key,rim).first->second;
}

void FightView::draw_fighters(QPainter& p){
 auto& m=bout_.match;
 const double sx=width()/640.0,floor=height()*.82;
 for(unsigned i=0;i<2;++i){
  const auto& real=m.positions[i];
  auto b=real;b.x=drawn_positions()[i].x; // 120 fps blend; sprite choice below uses the real step
  // On the layered arena the fighters live in the same window as the floor
  // (review fix: they used to slide against it).
  const bool staged=arena_id()=="stage";const auto v=staged?stage_view():arena::View{};
  const double h=b.height*sx*1.5*v.zoom,cx=staged?arena::to_view_x(b.x+b.width/2,v,width()):(b.x+b.width/2)*sx;
  const auto react=bout_.reaction[i].kind;
  int cell=1+int(std::fmod(real.x/6.0,20.0));
  if(m.stage.match().attacking(i+1))cell=9;
  if(react==fighting::Reaction::Hitstun)cell=19;
  if(react==fighting::Reaction::Rising)cell=9;
  if(std::abs(real.x-(i?500:100))<0.01)cell=0;
  const QRectF src(cell%7*256,cell/7*256,256,256);
  p.save();p.translate(cx,floor);
  if(m.facing.faces_left(i+1))p.scale(-1,1);
  if(react==fighting::Reaction::Hitstun)p.translate(((bout_.reaction[i].left/2)%2?-3:3)*sx,0);
  if(react==fighting::Reaction::Down){p.rotate(-90);p.translate(-h*.35,-h*.35);}
  if(react==fighting::Reaction::Rising){const double t=double(bout_.reaction[i].left)/std::max(1u,bout_.rules.rise_steps);p.rotate(-90*t*t);}
  const auto* hp=m.stage.match().roster().active_health(i+1);
  if(hp&&hp->blocking)p.setOpacity(.7);
  if(arena_id()=="stage"&&!rimHidden_){
   // Readability on the layered arena: a light rim around the silhouette
   // (presentation only; the built-in arenas and their movies are unchanged).
   const QImage& rim=rim_for(pick_[i],cell);const double pad=h*rim_pad/256.0;
   p.drawImage(QRectF(-h*.5-pad,-h*.98-pad,h+2*pad,h+2*pad),rim);
  }
  p.drawImage(QRectF(-h*.5,-h*.98,h,h),roster_[std::size_t(pick_[i])].sheet,src);
  p.restore();
  if(overlay_){p.setPen(QPen(Qt::green,1));p.setBrush(Qt::NoBrush);const double ox=staged?arena::to_view_x(b.x,v,width()):b.x*sx,s2=sx*v.zoom;p.drawRect(QRectF(ox,floor-b.height*s2,b.width*s2,b.height*s2));}
 }
}

QString FightView::round_banner()const{
 using fighting::BoutPhase;using fighting::RoundEnd;
 if(bout_.phase==BoutPhase::Intro)return bout_.phase_left>bout_.rules.intro_steps/2?tr("Round %1").arg(bout_.round):tr("Fight!");
 if(bout_.phase==BoutPhase::RoundOver)return bout_.round_end==RoundEnd::KnockOut?tr("K.O."):bout_.round_end==RoundEnd::Draw?tr("Draw"):tr("Time");
 return {};
}

void FightView::draw_hud(QPainter& p){
 auto& roster=bout_.match.stage.match().roster();
 for(unsigned i=0;i<2;++i){
  const auto* hp=roster.active_health(i+1);
  const double frac=hp?hp->hp/double(config_.hp):0;
  const QRectF bar(i?width()*.56:width()*.04,16,width()*.36,14);
  p.setPen(Qt::NoPen);p.setBrush(QColor(30,30,30,200));p.drawRect(bar);
  p.setBrush(frac>.3?QColor(230,200,60):QColor(220,70,50));
  p.drawRect(i?QRectF(bar.right()-bar.width()*frac,bar.top(),bar.width()*frac,bar.height()):QRectF(bar.left(),bar.top(),bar.width()*frac,bar.height()));
  p.setPen(Qt::white);
  p.drawText(QPointF(bar.left(),bar.bottom()+16),name(i+1)+(i&&!versus_?tr(" (CPU %1)").arg(cpuLevel_):QString()));
  // Round wins as pips under the bar.
  for(unsigned w=0;w<bout_.rules.rounds_to_win;++w){
   const double x=i?bar.right()-10-w*14:bar.left()+w*14;
   p.setBrush(w<bout_.wins[i]?QColor(250,220,90):QColor(60,60,60));p.setPen(Qt::NoPen);p.drawEllipse(QPointF(x+5,bar.bottom()+26),5,5);
  }
 }
 QFont f=font();f.setPointSize(16);f.setBold(true);p.setFont(f);p.setPen(Qt::white);
 p.drawText(QRectF(width()*.4,8,width()*.2,30),Qt::AlignCenter,bout_.rules.round_seconds?QString::number(bout_.seconds_left()):QStringLiteral("∞"));
 const auto banner=round_banner();
 if(!banner.isEmpty()){f.setPointSize(30);p.setFont(f);p.drawText(rect(),Qt::AlignCenter,banner);}
}

// Portrait (fitted, aspect kept) or, without one, the sheet's first cell;
// the credit line under it.
void FightView::draw_portrait(QPainter& p,const QRectF& box,const FighterEntry& f){
 if(!f.portrait.isNull()){
  const QSizeF fit=QSizeF(f.portrait.size()).scaled(box.size()-QSizeF(0,24),Qt::KeepAspectRatio);
  const QRectF r(box.center().x()-fit.width()/2,box.top(),fit.width(),fit.height());
  p.drawImage(r,f.portrait);p.setPen(QPen(QColor(255,236,210),2));p.setBrush(Qt::NoBrush);p.drawRect(r);
  if(!f.credit.isEmpty()){QFont c=font();c.setPointSize(9);p.setFont(c);p.setPen(QColor(220,220,220));
   p.drawText(QRectF(box.left()-40,r.bottom()+4,box.width()+80,20),Qt::AlignHCenter|Qt::AlignTop,f.credit);}
  return;
 }
 const QImage sheet=f.sheet.isNull()?QImage(":/editor/ember.png"):f.sheet;
 const double side=std::min(box.width(),box.height());
 p.drawImage(QRectF(box.center().x()-side/2,box.top(),side,side),sheet,QRectF(0,0,256,256));
}

void FightView::draw_menu(QPainter& p,const QString& title,const QStringList& items,int current,const QString& hint){
 p.fillRect(rect(),QColor(0,0,0,150));
 QFont f=font();f.setPointSize(24);f.setBold(true);p.setFont(f);p.setPen(Qt::white);
 p.drawText(QRectF(0,height()*.12,width(),50),Qt::AlignCenter,title);
 f.setPointSize(14);f.setBold(false);p.setFont(f);
 for(int i=0;i<items.size();++i){
  p.setPen(i==current?QColor(250,220,90):QColor(220,220,220));
  p.drawText(QRectF(0,height()*.3+i*30,width(),28),Qt::AlignCenter,(i==current?"▶ ":"")+items[i]);
 }
 f.setPointSize(10);p.setFont(f);p.setPen(QColor(200,200,200));
 p.drawText(QRectF(0,height()-34,width(),24),Qt::AlignCenter,hint);
}

void FightView::paintEvent(QPaintEvent*){
 QPainter p(this);
 p.setRenderHint(QPainter::SmoothPixmapTransform);
 draw_arena(p);
 if(screen_==Screen::Bout||screen_==Screen::Paused||screen_==Screen::Results){draw_fighters(p);draw_hud(p);}
 if(!caption_.isEmpty()){QFont f=font();f.setPointSize(14);f.setBold(true);p.setFont(f);p.setPen(QColor(250,220,90));
  p.drawText(QRectF(0,height()-40,width()-16,30),Qt::AlignRight|Qt::AlignVCenter,caption_);}
 if(playing_back_)return; // movie frames: no menus
 switch(screen_){
 case Screen::Title:draw_menu(p,tr("MTB Fight"),option_lines(int(rules_.round_seconds),int(rules_.rounds_to_win),cpuLevel_),menu_,tr("Up/Down choose, Left/Right change, Enter select, Esc leave"));break;
 case Screen::Controls:{
  QStringList items;
  for(int pl=0;pl<2;++pl)for(int a=0;a<ActionCount;++a)
   items<<tr("P%1 %2: %3").arg(pl+1).arg(action_names[a]).arg(remapping_==pl*ActionCount+a?tr("press a key..."):QKeySequence(keys_[pl][a]).toString());
  items<<tr("Back");
  draw_menu(p,tr("Controls"),items,menu_,tr("Enter then press a key to remap. Controllers: d-pad/stick move, A attack, X guard."));break;}
 case Screen::Select:{
  auto label=[&](unsigned pl){const auto& f=roster_[std::size_t(pick_[pl-1])];return f.standIn?tr("%1 (model in progress)").arg(f.name):f.name;};
  QStringList items{tr("P1: ◀ %1 ▶").arg(label(1)),!versus_?tr("CPU: %1").arg(label(2)):tr("P2: ◀ %1 ▶").arg(label(2))};
  draw_menu(p,tr("Choose fighters"),items,selecting_,tr("Left/Right change, Enter confirm, Esc back"));
  for(unsigned i=0;i<2;++i)draw_portrait(p,QRectF(width()*(i?.60:.16),height()*.42,height()*.40,height()*.52),roster_[std::size_t(pick_[i])]);
  break;}
 case Screen::Arena:draw_menu(p,tr("Choose arena"),{tr("◀ %1 ▶").arg(arenaList_[std::size_t(arena_)].name)},0,tr("Left/Right change, Enter fight, Esc back"));break;
 case Screen::Paused:draw_menu(p,tr("Paused"),{tr("Resume"),tr("Restart bout"),tr("Quit to title")},menu_,tr("P resumes"));break;
 case Screen::Results:
  draw_menu(p,bout_.bout_winner?tr("%1 wins %2-%3").arg(name(bout_.bout_winner)).arg(bout_.wins[0]).arg(bout_.wins[1]):tr("Drawn bout"),{tr("Rematch"),tr("Title")},menu_,QString());
  if(bout_.bout_winner)draw_portrait(p,QRectF(width()*.04,height()*.30,height()*.40,height()*.52),roster_[std::size_t(pick_[bout_.bout_winner-1])]);
  break;
 case Screen::Bout:break;
 }
}
}
namespace mtb::editor {
void FightView::set_cpu(int level){if(level<0){versus_=true;return;}cpuLevel_=std::clamp(level,0,3);versus_=false;}
}
