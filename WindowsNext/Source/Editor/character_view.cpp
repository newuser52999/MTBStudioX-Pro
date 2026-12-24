#include "editor_views.hpp"
#include "cinema_scene.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace mtb::editor {
namespace {
using V=QVector3D;
struct Point {float x,y,z; V rgb;};

// Orthographic software preview also works on machines without OpenGL.
// Shade shared vertices once, then interpolate colour and depth per pixel.
QImage preview(const cinema::Scene& scene,QSize size,float yaw,float zoom,bool face,int lighting){
 const int w=size.width(),h=size.height();
 QImage image(w,h,QImage::Format_RGB32);
 QPainter p(&image);
 QRadialGradient bg(w*.48,h*.38,std::max(w,h)*.82);
 bg.setColorAt(0,QColor(lighting==1?"#a15c47":lighting==2?"#356989":"#46566b"));
 bg.setColorAt(1,QColor(lighting==1?"#27152a":"#121923"));
 p.fillRect(image.rect(),bg);
 const float scale=scene.scale;
 const float span=1.53f+.028f*scene.armClearance;
 const float factor=zoom*(face?std::min(w/.6f,h/.62f):std::min(w/span,h/2.28f)*(.77f+.23f*scale));
 const float center=face?1.63f:1.f/(.77f+.23f*scale);
 if(!face){
  const float floor=h*.5f+center*factor;
  QRadialGradient shadow(w*.5f,0,factor*.42f);
  shadow.setColorAt(0,QColor(4,7,14,180));shadow.setColorAt(1,QColor(4,7,14,0));
  p.translate(0,floor);p.scale(1,.14);p.fillRect(QRectF(0,-factor,w,2*factor),shadow);
 }
 p.end();
 std::vector<float> depths(size_t(w)*h,-100.f);
 std::vector<Point> points;
 points.reserve(scene.vertices.size());
 const auto turn=QQuaternion::fromAxisAndAngle(0,1,0,yaw);
 const V key=(lighting==1?V(.94f,.4f,.22f):lighting==2?V(-.86f,.6f,.3f):V(-.64f,.65f,.85f)).normalized();
 const V tint=lighting==1?V(1.38f,.63f,.32f):lighting==2?V(.53f,.82f,1.28f):V(1.03f,.99f,.96f);
 const V edge=lighting==1?V(1.f,.49f,.18f):V(.55f,.81f,1.f);
 const auto right=QQuaternion::fromAxisAndAngle(0,0,1,-29+scene.armClearance);
 const auto left=right.conjugated();
 for(const auto& v:scene.vertices){
  V pos=v.position/scale,n=v.normal;
  // Finger bones follow the same shoulder rotation as their hand.
  if((v.joint>=6&&v.joint<14)||v.joint>=22){
   const bool r=v.joint>=22?v.joint>=37:v.joint>=10;
   const auto pivot=scene.joints[r?10:6].bind/scale;
   const auto rot=r?right:left;
   pos=pivot+rot.rotatedVector(pos-pivot);
   n=rot.rotatedVector(n);
  }
  pos=turn.rotatedVector(pos);n=turn.rotatedVector(n);
  const float light=std::max(0.f,.19f+.77f*V::dotProduct(n,key));
  const float rim=std::pow(std::max(0.f,1.f-std::abs(n.z())),3.f)*(.10f+.31f*std::max(0.f,n.x()+n.y()*.5f));
  const float sheen=.075f*std::pow(std::max(0.f,V::dotProduct(n,(key+V(0,0,1)).normalized())),24.f);
  V rgb=v.color*(V(.28f,.29f,.36f)+tint*light)+edge*rim+tint*sheen;
  for(int i=0;i<3;++i)rgb[i]=255*std::pow(std::clamp(rgb[i],0.f,1.f),1.f/2.2f);
  points.push_back({w*.5f+pos.x()*factor,h*.5f+(center-pos.y())*factor,pos.z(),rgb});
 }
 const auto& indices=scene.indices;
 for(size_t k=0;k<indices.size();k+=3){
  const Point &a=points[indices[k]],&b=points[indices[k+1]],&c=points[indices[k+2]];
  const float bx=b.x-a.x,by=b.y-a.y,cx=c.x-a.x,cy=c.y-a.y,det=bx*cy-by*cx;
  if(det>=-1e-6f)continue;
  const int x0=std::max(0,int(std::min({a.x,b.x,c.x}))),x1=std::min(w-1,int(std::max({a.x,b.x,c.x})));
  const int y0=std::max(0,int(std::min({a.y,b.y,c.y}))),y1=std::min(h-1,int(std::max({a.y,b.y,c.y})));
  for(int y=y0;y<=y1;++y){
   auto* line=reinterpret_cast<QRgb*>(image.scanLine(y));
   for(int x=x0;x<=x1;++x){
    const float px=x+.5f-a.x,py=y+.5f-a.y;
    const float u=(px*cy-py*cx)/det,v=(py*bx-px*by)/det,t=1-u-v;
    if(u<0||v<0||t<0)continue;
    auto& z=depths[size_t(w)*y+x];
    const float depth=t*a.z+u*b.z+v*c.z;
    if(depth<z)continue;
    z=depth;
    const V color=t*a.rgb+u*b.rgb+v*c.rgb;
    line[x]=qRgb(int(color.x()),int(color.y()),int(color.z()));
   }
  }
 }
 // Estimate contact shadows from opposing depth samples. Subtracting
 // the local slope avoids darkening flat surfaces at grazing angles.
 const int radius=std::clamp(int(.018f*factor),2,std::max(2,std::min(w,h)/4));
 const int offsets[]={radius,radius*w,(radius/2)*(w+1),(radius/2)*(w-1)};
 for(int y=radius;y<h-radius;++y){
  auto* line=reinterpret_cast<QRgb*>(image.scanLine(y));
  for(int x=radius;x<w-radius;++x){
   const auto i=size_t(y)*w+x;
   if(depths[i]<-90)continue;
   float shade=0;
   for(int offset:offsets){
    auto sample=[&](int delta){
     const float gap=depths[i+delta]-depths[i];
     return std::clamp((.072f-std::abs(gap))*24,0.f,1.f)*std::clamp(gap*52,-1.f,1.f);
    };
    shade+=std::max(0.f,sample(offset)+sample(-offset));
   }
   const float ao=1-.048f*shade;
   line[x]=qRgb(int(qRed(line[x])*ao),int(qGreen(line[x])*ao),int(qBlue(line[x])*ao));
  }
 }
 return image;
}
}
CharacterView::CharacterView(QWidget* parent):QWidget(parent){
 setMinimumSize(240,320);setAttribute(Qt::WA_OpaquePaintEvent);
 setCursor(Qt::OpenHandCursor);
 setToolTip(tr("Drag to turn · Scroll to zoom · Double-click to reset"));
}
void CharacterView::set_model(const character::CharacterModel& model,const QJsonObject& appearance){
 auto recipe=cinema::Recipe::from(model,{});
 recipe.appearance=appearance;recipe.palette=3;recipe.gait=0;recipe.shots="wide:2";
 auto scene=std::make_shared<cinema::Scene>();
 if(scene->build(recipe))scene_=std::move(scene);else scene_.reset();
 invalidate();
}
void CharacterView::reset_angle(){yaw_=0;zoom_=1;invalidate();}
void CharacterView::focus_portrait(bool portrait){portrait_=portrait;zoom_=1;invalidate();}
void CharacterView::mouseDoubleClickEvent(QMouseEvent*){reset_angle();}
void CharacterView::mousePressEvent(QMouseEvent* e){last_=e->position();}
void CharacterView::mouseMoveEvent(QMouseEvent* e){
 if(!(e->buttons()&Qt::LeftButton))return;
 yaw_=std::remainder(yaw_+float(e->position().x()-last_.x())*.65f,360.f);
 last_=e->position();invalidate();
}
void CharacterView::wheelEvent(QWheelEvent* e){
 zoom_=std::clamp(zoom_+e->angleDelta().y()/1200.f,.65f,2.4f);invalidate();
}
void CharacterView::paintEvent(QPaintEvent*){
 QPainter p(this);
 if(!scene_){p.fillRect(rect(),QColor("#182131"));return;}
 const auto target=(size()*2).scaled(1500,1500,Qt::KeepAspectRatio).boundedTo(size()*2);
 if(image_.size()!=target)image_=preview(*scene_,target,yaw_,zoom_,portrait_,lighting_);
 p.setRenderHint(QPainter::SmoothPixmapTransform);
 p.drawImage(rect(),image_);
 p.setPen(QColor("#deebf6"));
 const auto& recipe=scene_->recipe;
 p.drawText(rect().adjusted(14,12,-82,-12),Qt::AlignLeft|Qt::AlignTop,
            fontMetrics().elidedText(recipe.name,Qt::ElideRight,width()-102));
 p.drawText(rect().adjusted(14,12,-14,-12),Qt::AlignRight|Qt::AlignTop,QString("%1 m").arg(recipe.height,0,'f',2));
}
}
