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
QImage preview(const cinema::Scene& scene,QSize size,float yaw,float zoom,bool face){
 const int w=size.width(),h=size.height();
 QImage image(w,h,QImage::Format_RGB32);
 QPainter p(&image);
 QRadialGradient bg(w*.48,h*.38,std::max(w,h)*.82);
 bg.setColorAt(0,QColor("#46566b"));bg.setColorAt(1,QColor("#121923"));
 p.fillRect(image.rect(),bg);
 const float scale=scene.scale;
 const float factor=zoom*(face?std::min(w/.66f,h/.69f):std::min(w/1.42f,h/2.16f));
 const float center=face?1.62f:.96f;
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
 const V key=V(-.5f,.7f,.85f).normalized();
 const auto right=QQuaternion::fromAxisAndAngle(0,0,1,-29);
 const auto left=right.conjugated();
 for(const auto& v:scene.vertices){
  V pos=v.position/scale,n=v.normal;
  if(v.joint>=6&&v.joint<14){
   const bool r=v.joint>=10;
   const auto pivot=scene.joints[r?10:6].bind/scale;
   const auto rot=r?right:left;
   pos=pivot+rot.rotatedVector(pos-pivot);
   n=rot.rotatedVector(n);
  }
  pos=turn.rotatedVector(pos);n=turn.rotatedVector(n);
  const float light=.40f+.77f*std::max(0.f,V::dotProduct(n,key));
  const float rim=.095f*std::pow(1.f-std::abs(n.z()),3.f);
  V rgb=v.color*light+V(.6f,.81f,1.f)*rim;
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
 if(image_.size()!=target)image_=preview(*scene_,target,yaw_,zoom_,portrait_);
 p.setRenderHint(QPainter::SmoothPixmapTransform);
 p.drawImage(rect(),image_);
 p.setPen(QColor("#deebf6"));
 const auto& recipe=scene_->recipe;
 p.drawText(rect().adjusted(14,12,-82,-12),Qt::AlignLeft|Qt::AlignTop,
            fontMetrics().elidedText(recipe.name,Qt::ElideRight,width()-102));
 p.drawText(rect().adjusted(14,12,-14,-12),Qt::AlignRight|Qt::AlignTop,QString("%1 m").arg(recipe.height,0,'f',2));
}
}
