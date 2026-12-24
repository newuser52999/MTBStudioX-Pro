#include "character_runtime.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace mtb::editor {
namespace rt=mtbx::character;
using Scene=CharacterSession::Scene;
using Vec=mtbx::procgen::Vec3;
namespace {
struct Camera {
 QPointF origin;
 Vec target,right,up,eye;
 double pixels;
 QPointF operator()(Vec p) const {
  const auto d=rt::ik_sub(p,target);
  return origin+QPointF(rt::ik_dot(d,right),-rt::ik_dot(d,up))*pixels;
 }
};

void draw_box(QPainter& p,const Camera& camera,const rt::Solid3D& box,bool physics) {
 const auto half=box.half_extent;
 Vec corners[8];
 for(int i=0;i<8;++i) {
  const Vec local{i&1?half.x:-half.x,i&2?half.y:-half.y,i&4?half.z:-half.z};
  corners[i]=rt::ik_add_scaled(box.center,rt::rotate(box.rotation,local),1);
 }
 const bool boundary=box.id>=6;
 const QColor base=box.id==2?QColor("#375573"):QColor("#303d63");
 const QColor outline=physics?QColor("#7999c1"):base.lighter(118);
 p.setPen(QPen(outline,1));
 const auto eye=rt::rotate({-box.rotation.x,-box.rotation.y,-box.rotation.z,box.rotation.w},camera.eye);
 auto face=[&](int start,int a,int b,QColor fill){
  QPolygonF poly;
  for(int i:{start,start+a,start+a+b,start+b})poly<<camera(corners[i]);
  if(boundary)fill.setAlpha(24);
  p.setBrush(fill);p.drawPolygon(poly);
 };
 face(eye.x>0?1:0,2,4,base.darker(135));
 face(eye.z>0?4:0,1,2,base.darker(115));
 face(2,1,4,base);
 if(box.id==2&&!boundary){
  p.setPen(QPen(QColor("#60e0ce"),2));
  for(int i:{2,7})for(int j:{3,6})p.drawLine(camera(corners[i]),camera(corners[j]));
 }
}

// Orthographic depth buffer for the posed triangles. The viewport can run
// offscreen on the same software renderer as the rest of Character Studio.
bool draw_surface(QPainter& painter,const Camera& camera,const GlbMesh& mesh,
                  const std::vector<Vec>& points,QSize viewport){
 struct Screen {double x,y,z;};
 const double factor=std::min({1.,2048./viewport.width(),2048./viewport.height()});
 const int w=std::max(1,int(viewport.width()*factor)),h=std::max(1,int(viewport.height()*factor));
 QImage image(w,h,QImage::Format_ARGB32_Premultiplied);
 if(image.isNull())return false;
 image.fill(Qt::transparent);
 std::vector<double> depths(std::size_t(w)*std::size_t(h),-1.e30);
 std::vector<Screen> projected;
 projected.reserve(points.size());
 for(const auto point:points){
  const auto uv=camera(point)*factor;
  projected.push_back({uv.x(),uv.y(),rt::ik_dot(point,camera.eye)});
 }
 // Bound overdraw even for pathological input with many overlapping faces.
 std::size_t budget=32'000'000;
 bool drawn=false;
 for(std::size_t t=0;t<mesh.triangles();++t){
  const auto i=mesh.indices[3*t],j=mesh.indices[3*t+1],k=mesh.indices[3*t+2];
  const auto a=projected[i],b=projected[j],c=projected[k];
  const double det=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
  if(std::abs(det)<1.e-6)continue;
  const int x0=std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
  const int y0=std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
  const int x1=std::min(w,int(std::ceil(std::max({a.x,b.x,c.x}))));
  const int y1=std::min(h,int(std::ceil(std::max({a.y,b.y,c.y}))));
  if(x0>=x1||y0>=y1)continue;
  const auto cost=std::size_t(x1-x0)*std::size_t(y1-y0);
  if(cost>budget)return false;
  budget-=cost;
  const Vec normal=rt::ik_cross(rt::ik_sub(points[j],points[i]),rt::ik_sub(points[k],points[i]));
  const auto light=rt::ik_add_scaled(camera.eye,{-.35,.85,.25},1);
  const double intensity=.49+.62*std::clamp(rt::ik_dot(normal,light)*(det>0?-1.:1.)/std::max(1.e-18,rt::ik_length(normal)),0.,1.);
  const auto base=mesh.colors[t];
  const auto shade=[&](int v){return std::min(255,int(v*intensity));};
  const auto rgb=qRgb(shade(qRed(base)),shade(qGreen(base)),shade(qBlue(base)));
  for(int y=y0;y<y1;++y){
   auto* row=reinterpret_cast<QRgb*>(image.scanLine(y));
   for(int x=x0;x<x1;++x){
    const double u=((x+.5-a.x)*(c.y-a.y)-(y+.5-a.y)*(c.x-a.x))/det;
    const double v=((y+.5-a.y)*(b.x-a.x)-(x+.5-a.x)*(b.y-a.y))/det;
    if(u<0||v<0||u+v>1)continue;
    const double z=a.z+u*(b.z-a.z)+v*(c.z-a.z);
    auto& nearest=depths[std::size_t(y*w+x)];
    if(z>nearest){nearest=z;row[x]=rgb;drawn=true;}
   }
  }
 }
 painter.drawImage(QRect(QPoint(0,0),viewport),image);
 return drawn;
}

void draw_rig(QPainter& p,const CharacterSession& session,const Camera& camera) {
 const auto& world=session.pose().world;
 const double unit=session.scale()*camera.pixels;
 struct Link {std::size_t a,b;double width;QColor color;double depth;};
 std::vector<Link> pieces;
 const QColor blue("#628eff"),pale("#d1e4ff"),dark("#263b62"),aqua("#51ddc6");
 const auto link=[&](std::size_t a,std::size_t b,double width,QColor color){
  const auto mid=rt::ik_add_scaled(world[a].position,rt::ik_sub(world[b].position,world[a].position),.5);
  pieces.push_back({a,b,width,color,rt::ik_dot(mid,camera.eye)});
 };
 link(1,3,.31,blue);link(6,10,.20,blue);link(14,18,.17,dark);link(3,5,.11,dark);
 for(std::size_t i:{6U,10U,14U,18U}) {
  const bool leg=i>=14;
  link(i,i+1,leg?.17:.135,leg?blue:pale);
  link(i+1,i+2,leg?.128:.112,pale);link(i+2,i+3,leg?.135:.113,dark);
  link(i+1,i+1,leg?.146:.122,dark);link(i,i,leg?.17:.155,blue);
 }
 link(5,5,.29,pale);
 std::stable_sort(pieces.begin(),pieces.end(),[](const Link& a,const Link& b){return a.depth<b.depth;});
 const auto stroke=[&](Vec a,Vec b,double width,QColor color) {
  const auto pa=camera(a),pb=camera(b);
  const double w=std::max(1.,unit*width);
  QLinearGradient g(pa-QPointF(.45*w,.35*w),pa+QPointF(.55*w,.45*w));
  g.setColorAt(0,color.lighter(125));g.setColorAt(.48,color);g.setColorAt(1,color.darker(132));
  if(QLineF(pa,pb).length()<.2){
   p.setPen(QPen(color.darker(160),1));p.setBrush(g);p.drawEllipse(pa,w/2,w/2);
  }else{
   p.setPen(QPen(color.darker(160),w+1,Qt::SolidLine,Qt::RoundCap));p.drawLine(pa,pb);
   p.setPen(QPen(QBrush(g),w,Qt::SolidLine,Qt::RoundCap));p.drawLine(pa,pb);
  }
 };
 for(const auto& part:pieces) {
  const auto& joint=world[part.b];
  stroke(world[part.a].position,joint.position,part.width,part.color);
  if(part.b==5) {
   const auto forward=rt::rotate(joint.rotation,{0,0,1});
   if(rt::ik_dot(forward,camera.eye)>-.25){
    const auto point=[&](double x){return rt::ik_add_scaled(joint.position,
     rt::rotate(joint.rotation,{x,.005,.112}),session.scale());};
    stroke(point(-.073),point(.073),.088,dark);
    stroke(point(-.05),point(.05),.022,aqua);
   }
  } else if(part.b==17||part.b==21) {
   const auto shoe=[&](double z){return rt::ik_add_scaled(joint.position,
    rt::rotate(joint.rotation,{0,-.056,z}),session.scale());};
   stroke(shoe(-.033),shoe(.13),.12,dark);
   stroke(shoe(.015),shoe(.122),.066,aqua);
  }
 }
}
void draw_bones(QPainter& p,const CharacterSession& session,const Camera& camera) {
 const auto& world=session.pose().world;
 const auto& rig=session.rig().joints;
 p.setPen(QPen(QColor("#ffd373"),1.5));p.setBrush(QColor("#fff4bc"));
 for(std::size_t i=2;i<22;++i) {
  auto point=camera(world[i].position);
  p.drawLine(point,camera(world[std::size_t(rig[i].parent)].position));p.drawEllipse(point,3,3);
 }
}

QString phase(const CharacterSession& sim) {
 if(sim.scene()==Scene::Climb){
  switch(sim.climb().phase) {
   case rt::ClimbPhase::Reach:return "Reach";
   case rt::ClimbPhase::Brace:return "Grip";
   case rt::ClimbPhase::Pull:return "Pull up";
   case rt::ClimbPhase::Mantle:return "Transfer";
   case rt::ClimbPhase::Stand:return "Stand";
   default:return "Complete";
  }
 }
 switch(sim.state()){
  case rt::RagdollState::Falling:return "Ragdoll";
  case rt::RagdollState::Resting:return "Resting";
  case rt::RagdollState::Recovering:return "Recovering";
  default:break;
 }
 if(sim.scene()==Scene::Live) {
  if(sim.contacts().wall)return "Wall contact";
  if(!sim.body().support)return sim.body().velocity.y>0?"Jump":"Falling";
 }
 switch(sim.animation().jump_phase){
  case rt::JumpPhase::Preparation:return "Push off";
  case rt::JumpPhase::Flight:return "Jump";
  case rt::JumpPhase::Landing:return "Landing";
  default:break;
 }
 const double speed=sim.animation().forward_speed/sim.scale();
 return speed<.01?"Idle":speed<1.7?"Walk":"Run";
}
}

CharacterCanvas::CharacterCanvas(const CharacterSession& s,QWidget* parent):QWidget(parent),sim_(s){
 setFocusPolicy(Qt::StrongFocus);setMinimumSize(180,150);setCursor(Qt::OpenHandCursor);
 setAccessibleName(tr("Character simulation"));home();
}
void CharacterCanvas::home(){
 yaw_=sim_.duration()?-1.28:-.72;pitch_=sim_.duration()?.20:.32;zoom_=1;update();
}
void CharacterCanvas::mousePressEvent(QMouseEvent* e){drag_=e->position();setFocus();}
void CharacterCanvas::mouseMoveEvent(QMouseEvent* e){
 if(!(e->buttons()&Qt::LeftButton))return;
 const auto delta=e->position()-drag_;drag_=e->position();
 yaw_+=delta.x()*.01;pitch_=std::clamp(pitch_+delta.y()*.008,.05,1.35);update();
}
void CharacterCanvas::wheelEvent(QWheelEvent* e){
 zoom_=std::clamp(zoom_*std::pow(1.12,e->angleDelta().y()/120.),.5,2.5);update();e->accept();
}

void CharacterCanvas::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient sky(0,0,0,height());
 sky.setColorAt(0,QColor("#0b132b"));sky.setColorAt(1,QColor("#23365a"));p.fillRect(rect(),sky);
 const auto& world=sim_.pose().world;
 if(world.size()<22)return;
 const double s=sim_.scale(),sy=std::sin(yaw_),cy=std::cos(yaw_),sp=std::sin(pitch_),cp=std::cos(pitch_);
 const auto pelvis=world[1].position;
 const double pixels=zoom_*std::min(width()/3.9,height()/(sim_.duration()?3.7:4.4))/s;
 const Camera camera{{width()*.5,height()*.52},pelvis,{cy,0,-sy},{-sp*sy,cp,-sp*cy},{cp*sy,sp,cp*cy},pixels};
 const auto line=[&](Vec a,Vec b){p.drawLine(camera(a),camera(b));};
 if(sim_.terrain().heights.empty()){
  const double y=sim_.scene()==Scene::Live?-.7*s:0;
  p.setPen(QColor("#394e74"));
  for(int i=-14;i<=14;++i){
   line({i*.5*s,y,-7*s},{i*.5*s,y,7*s});line({-7*s,y,i*.5*s},{7*s,y,i*.5*s});
  }
  std::vector<const rt::Solid3D*> boxes;
  for(const auto& box:sim_.solids())if(box.id!=1&&(physics||box.id<6))boxes.push_back(&box);
  std::stable_sort(boxes.begin(),boxes.end(),[&](auto* a,auto* b){
   return rt::ik_dot(a->center,camera.eye)<rt::ik_dot(b->center,camera.eye);
  });
  for(const auto* box:boxes)draw_box(p,camera,*box,physics);
 }else{
  const auto& terrain=sim_.terrain();
  auto vertex=[&](int i,double x){return Vec{x*s,terrain.heights[std::size_t(2*i)],i*.25*s};};
  p.setPen(QPen(QColor("#405b80"),1));p.setBrush(QColor("#203857"));
  for(int j=0;j<128;++j){
   const int i=cy<0?127-j:j;
   QPolygonF poly;poly<<camera(vertex(i,0))<<camera(vertex(i,10))<<camera(vertex(i+1,10))<<camera(vertex(i+1,0));
   p.drawPolygon(poly);
   for(int x=1;x<20;++x)line(vertex(i,.5*x),vertex(i+1,.5*x));
   p.setPen(QPen(QColor("#6c80c3"),2));line(vertex(i,5),vertex(i+1,5));p.setPen(QColor("#405b80"));
  }
 }
 const auto& body=sim_.body();
 const bool live=sim_.scene()==Scene::Live;
 if(live&&!sim_.ragdoll()){
  const double floor=body.support==2?sim_.solids()[1].center.y+.17*s:-.7*s;
  p.setPen(Qt::NoPen);p.setBrush(QColor(6,10,26,90));
  p.drawEllipse(camera({body.feet.x,floor,body.feet.z}),.49*pixels*s,.48*pixels*s*sp);
 }
 std::vector<Vec> deformed;
 drawn_mesh=show_mesh&&mesh.deform(sim_.pose(),deformed)&&draw_surface(p,camera,*mesh.source(),deformed,size());
 if(!drawn_mesh)draw_rig(p,sim_,camera);
 if(skeleton)draw_bones(p,sim_,camera);
 const QColor cyan("#59f2d2"),orange("#ffae58");
 if(physics){
  p.setBrush(Qt::NoBrush);
  if(live&&!sim_.ragdoll()){
   p.setPen(QPen(sim_.contacts().wall?orange:cyan,1.5,Qt::DashLine));
   const auto lo=camera(rt::ik_add_scaled(body.feet,{0,1,0},body.radius));
   const auto hi=camera(rt::ik_add_scaled(body.feet,{0,1,0},body.height-body.radius));
   const double r=body.radius*pixels;
   p.drawRoundedRect(QRectF(hi.x()-r,hi.y()-r,2*r,lo.y()-hi.y()+2*r),r,r);
   p.setPen(QPen(orange,2));line(pelvis,rt::ik_add_scaled(pelvis,body.velocity,.25));
  }
  if(sim_.ragdoll()){
   p.setPen(QPen(orange,1.4));
   for(std::size_t i=1;i<22;++i)p.drawEllipse(camera(world[i].position),4,4);
  }else if(sim_.scene()==Scene::Climb){
   for(std::size_t side=0;side<2;++side){
    p.setPen(QPen(cyan,2));
    if(sim_.climb().hands[side]!=rt::Support::Free)p.drawEllipse(camera(world[9+4*side].position),8,8);
    if(sim_.climb().feet[side]!=rt::Support::Free)p.drawEllipse(camera(world[17+4*side].position),8,8);
   }
  }else for(const auto& foot:sim_.animation().feet)if(foot.planted){
   p.setPen(QPen(cyan,2));p.drawEllipse(camera(foot.sole),7,4);
   line(foot.sole,rt::ik_add_scaled(foot.sole,foot.ground.normal,.23*s));
  }
 }
 QString state=phase(sim_);
 if(show_mesh&&!drawn_mesh)state=tr("Mesh unavailable · ")+state;
 if(live&&!sim_.ragdoll()&&body.support==2)state+=tr("   /   Lift");
 const double speed=live?rt::ik_length(body.velocity):sim_.animation().forward_speed;
 if(!sim_.ragdoll()&&sim_.scene()!=Scene::Climb)state+=QStringLiteral("    %1 m/s").arg(speed,0,'f',2);
 const QRect label(12,12,p.fontMetrics().horizontalAdvance(state)+28,28);
 p.setPen(Qt::NoPen);p.setBrush(QColor(7,13,34,225));p.drawRoundedRect(label,7,7);
 p.setPen(cyan);p.drawText(label,Qt::AlignCenter,state);
 const auto heightText=QStringLiteral("%1 m").arg(1.8*s,0,'f',3);
 const int textWidth=p.fontMetrics().horizontalAdvance(heightText)+28;
 const QRect metres(width()-12-textWidth,12,textWidth,28);
 if(metres.left()>label.right()+8){
  p.setPen(Qt::NoPen);p.drawRoundedRect(metres,7,7);
  p.setPen(QColor("#c2d3ed"));p.drawText(metres,Qt::AlignCenter,heightText);
 }
 if(hasFocus()){p.setBrush(Qt::NoBrush);p.setPen(QColor("#7875d8"));p.drawRect(rect().adjusted(0,0,-1,-1));}
}
}
