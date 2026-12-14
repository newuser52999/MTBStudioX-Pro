#include "editor_views.hpp"
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#ifdef _WIN32
#include "../Core/dx12_device.hpp"
#include "../Core/dx12_viewport.hpp"
#endif

namespace mtb::editor {
using character::Body;using character::Face;

// ---------------------------------------------------------------- Character
CharacterView::CharacterView(QWidget* parent):QWidget(parent){
 setMinimumSize(240,320);
 setAttribute(Qt::WA_OpaquePaintEvent);
}

void CharacterView::paintEvent(QPaintEvent*){
 QPainter p(this);
 p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient bg(0,0,0,height());bg.setColorAt(0,QColor(30,34,44));bg.setColorAt(1,QColor(16,18,24));
 p.fillRect(rect(),bg);
 p.setPen(QColor(255,255,255,18));
 for(int y=height()-40;y>0;y-=32)p.drawLine(0,y,width(),y);
 const auto b=[&](Body f){return model_.body(f);};
 const auto f=[&](Face x){return model_.face(x);};
 // Height in metres scales the figure against a fixed 2.4 m frame.
 const double floor_y=height()-40;
 const double px_per_m=(height()-80)/2.4;
 const double total=b(Body::Height)*px_per_m*(0.9+0.2*b(Body::OverallSize));
 const double cx=width()/2.0;
 const double head_h=total*0.13*(0.85+0.3*f(Face::Height));
 const double head_w=head_h*(0.65+0.3*f(Face::Width));
 const double top=floor_y-total;
 const double neck=top+head_h;
 const double shoulder_y=neck+total*0.04;
 const double hip_y=top+total*0.52;
 const double bulk=0.85+0.25*b(Body::Mass)+0.15*b(Body::Fat);
 const double shoulders=total*0.13*(0.75+0.5*b(Body::Shoulders))*bulk*(0.9+0.2*b(Body::Muscle));
 const double chest=total*0.11*(0.75+0.5*b(Body::Chest))*bulk;
 const double waist=total*0.085*(0.7+0.6*b(Body::Waist))*(0.9+0.3*b(Body::Fat));
 const double hips=total*0.1*(0.75+0.5*b(Body::Hips))*bulk;
 const double arm=total*0.028*(0.7+0.6*b(Body::Arms))*(0.9+0.3*b(Body::Muscle));
 const double thigh=total*0.045*(0.7+0.6*b(Body::Thighs))*(0.9+0.2*b(Body::Legs));
 const double calf=total*0.03*(0.7+0.6*b(Body::Calves));
 const QColor skin(214,170,140),cloth(70,110,170),outline(10,12,16);
 p.setPen(QPen(outline,1.5));
 // Legs
 p.setBrush(cloth.darker(115));
 for(int side:{-1,1}){
  QPainterPath leg;
  const double hx=cx+side*hips*0.45;
  leg.moveTo(hx-thigh,hip_y);leg.lineTo(hx+thigh,hip_y);
  leg.lineTo(hx+side*2+calf,floor_y-6);leg.lineTo(hx+side*2-calf,floor_y-6);leg.closeSubpath();
  p.drawPath(leg);
  p.setBrush(QColor(40,40,46));p.drawRoundedRect(QRectF(hx-calf*1.4,floor_y-10,calf*2.8,10),3,3);p.setBrush(cloth.darker(115));
 }
 // Arms
 p.setBrush(skin);
 for(int side:{-1,1}){
  QPainterPath a;
  const double sx=cx+side*shoulders;
  a.moveTo(sx-arm,shoulder_y);a.lineTo(sx+arm,shoulder_y);
  a.lineTo(sx+side*total*0.03+arm*0.7,hip_y+total*0.08);a.lineTo(sx+side*total*0.03-arm*0.7,hip_y+total*0.08);a.closeSubpath();
  p.drawPath(a);
 }
 // Torso
 QPainterPath torso;
 torso.moveTo(cx-shoulders,shoulder_y);
 torso.cubicTo(cx-chest,shoulder_y+total*0.1,cx-waist,hip_y-total*0.12,cx-hips,hip_y);
 torso.lineTo(cx+hips,hip_y);
 torso.cubicTo(cx+waist,hip_y-total*0.12,cx+chest,shoulder_y+total*0.1,cx+shoulders,shoulder_y);
 torso.closeSubpath();
 p.setBrush(cloth);p.drawPath(torso);
 // Neck and head
 p.setBrush(skin);
 p.drawRect(QRectF(cx-head_w*0.22,neck-2,head_w*0.44,shoulder_y-neck+4));
 QPainterPath head;
 const double jaw=head_w*(0.55+0.4*f(Face::Jawline));
 const double chin=head_h*(0.08+0.12*f(Face::Chin));
 head.moveTo(cx-head_w/2,top+head_h*0.45);
 head.cubicTo(cx-head_w/2,top-head_h*0.05,cx+head_w/2,top-head_h*0.05,cx+head_w/2,top+head_h*0.45);
 head.cubicTo(cx+jaw/2,top+head_h*0.85,cx+jaw/4,neck+chin*0.2,cx,neck+chin*0.3);
 head.cubicTo(cx-jaw/4,neck+chin*0.2,cx-jaw/2,top+head_h*0.85,cx-head_w/2,top+head_h*0.45);
 p.drawPath(head);
 if(f(Face::Cheekbones)>0.5){
  p.setPen(QPen(skin.darker(125),1));
  for(int side:{-1,1})p.drawArc(QRectF(cx+side*head_w*0.28-head_w*0.12,top+head_h*0.5,head_w*0.24,head_h*0.12),0,side*180*16);
 }
 // Eyes, nose, mouth
 const double eye=head_w*0.06*(0.6+0.8*f(Face::EyeSize));
 const double spacing=head_w*(0.14+0.14*f(Face::EyeSpacing));
 p.setPen(Qt::NoPen);p.setBrush(QColor(250,250,250));
 for(int side:{-1,1})p.drawEllipse(QPointF(cx+side*spacing,top+head_h*0.45),eye*1.4,eye);
 p.setBrush(QColor(40,60,90));
 for(int side:{-1,1})p.drawEllipse(QPointF(cx+side*spacing,top+head_h*0.45),eye*0.6,eye*0.6);
 p.setPen(QPen(skin.darker(140),1.4));
 const double nose=head_h*(0.1+0.12*f(Face::NoseLength));
 p.drawLine(QPointF(cx,top+head_h*0.48),QPointF(cx+head_w*0.04*(0.5+f(Face::NoseSize)),top+head_h*0.48+nose));
 p.setPen(QPen(QColor(150,70,70),1.5+3*f(Face::LipThickness)));
 const double mouth=head_w*(0.12+0.18*f(Face::MouthSize));
 p.drawLine(QPointF(cx-mouth/2,top+head_h*0.78),QPointF(cx+mouth/2,top+head_h*0.78));
 // Readout
 p.setPen(QColor(200,205,215));
 p.drawText(QRectF(8,8,width()-16,20),Qt::AlignLeft,QString::fromStdWString(model_.name()));
 p.drawText(QRectF(8,8,width()-16,20),Qt::AlignRight,QStringLiteral("%1 m").arg(b(Body::Height),0,'f',2));
}

// ---------------------------------------------------------------- Stage
StageView::StageView(QWidget* parent):QWidget(parent){setMinimumSize(320,180);setAttribute(Qt::WA_OpaquePaintEvent);}

void StageView::set_stage(const stage::InteractiveStage& objects,const stage::StageConfig& config){
 objects_=objects.objects();
 layer_count_=0;for(const auto& l:config.layers)if(!l.path.empty())++layer_count_;
 update();
}

QRectF StageView::world_bounds()const{
 if(objects_.empty())return {0,0,1024,512};
 QRectF r;
 for(const auto& o:objects_){
  const auto& b=o.visual.bounds;
  r=r.united(QRectF(b.x,b.y,b.width,b.height));
 }
 return r.adjusted(-32,-r.height()*0.6-64,32,32);
}

QTransform StageView::view_transform()const{
 const QRectF w=world_bounds();
 const double s=std::min((width()-20)/w.width(),(height()-20)/w.height());
 QTransform t;
 t.translate(10+(width()-20-w.width()*s)/2,10+(height()-20-w.height()*s)/2);
 t.scale(s,s);t.translate(-w.x(),-w.y());
 return t;
}

void StageView::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient sky(0,0,0,height());sky.setColorAt(0,QColor(40,60,92));sky.setColorAt(1,QColor(18,22,30));
 p.fillRect(rect(),sky);
 if(objects_.empty()){
  p.setPen(QColor(200,205,215));
  p.drawText(rect(),Qt::AlignCenter,tr("No stage yet. Generate one or add objects."));
  return;
 }
 const QTransform t=view_transform();
 static const QColor colors[]={QColor(96,140,80),QColor(230,200,60),QColor(170,110,70),QColor(90,160,210),QColor(150,120,200),QColor(220,70,60)};
 for(const auto& o:objects_){
  const auto& b=o.visual.bounds;
  const QRectF r=t.mapRect(QRectF(b.x,b.y,b.width,b.height));
  QColor c=colors[std::min<unsigned>(static_cast<unsigned>(o.kind),5)];
  if(!o.enabled)c.setAlpha(80);
  p.setPen(o.visual.id==selected_?QPen(Qt::white,2):QPen(c.darker(140),1));
  p.setBrush(c);p.drawRect(r);
 }
 p.setPen(QColor(220,225,235));
 p.drawText(QRectF(8,6,width()-16,18),Qt::AlignLeft,tr("%1 objects, %2 background layers").arg(objects_.size()).arg(layer_count_));
}

void StageView::mousePressEvent(QMouseEvent* e){
 const QTransform inv=view_transform().inverted();
 const QPointF w=inv.map(e->position());
 for(auto it=objects_.rbegin();it!=objects_.rend();++it){
  const auto& b=it->visual.bounds;
  if(QRectF(b.x,b.y,b.width,b.height).contains(w)){selected_=it->visual.id;update();emit object_clicked(selected_);return;}
 }
 selected_=0;update();emit object_clicked(0);
}

// ---------------------------------------------------------------- Timeline
TimelineView::TimelineView(QWidget* parent):QWidget(parent){setMinimumHeight(120);setMouseTracking(false);setAttribute(Qt::WA_OpaquePaintEvent);}

void TimelineView::set_tracks(const QStringList& tracks,const std::vector<TimelineItem>& items,double length){
 tracks_=tracks;items_=items;length_=std::max(1.0,length);
 setMinimumHeight(ruler_+row_*std::max<int>(1,int(tracks_.size()))+8);
 update();
}
double TimelineView::to_x(double t)const{return header_+t/length_*(width()-header_-8);}
double TimelineView::to_time(double x)const{return std::clamp((x-header_)/(width()-header_-8)*length_,0.0,length_);}
QRectF TimelineView::item_rect(const TimelineItem& item)const{
 const double y=ruler_+item.track*row_+4;
 if(item.duration<=0)return {to_x(item.start)-6,y+3,12,row_-14.0};
 return {to_x(item.start),y,std::max(4.0,to_x(item.start+item.duration)-to_x(item.start)),row_-8.0};
}

void TimelineView::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 p.fillRect(rect(),QColor(22,24,30));
 p.fillRect(QRect(0,0,width(),ruler_),QColor(32,35,44));
 p.setPen(QColor(150,155,170));
 const double step=length_<=12?1:length_<=60?5:length_<=600?30:300;
 for(double t=0;t<=length_+1e-9;t+=step){
  const double x=to_x(t);p.drawLine(QPointF(x,ruler_-6),QPointF(x,ruler_));
  p.drawText(QPointF(x+3,ruler_-8),QStringLiteral("%1%2").arg(t).arg(unit));
 }
 for(int i=0;i<tracks_.size();++i){
  const int y=ruler_+i*row_;
  p.fillRect(QRect(0,y,width(),row_),i%2?QColor(26,28,36):QColor(30,32,40));
  p.setPen(QColor(200,205,215));
  p.drawText(QRect(6,y,header_-10,row_),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(tracks_[i],Qt::ElideRight,header_-12));
 }
 for(const auto& item:items_){
  const QRectF r=item_rect(item);
  p.setPen(item.id==selected_?QPen(Qt::white,2):QPen(item.color.darker(150),1));
  p.setBrush(item.color);
  if(item.duration<=0){
   QPolygonF d;d<<QPointF(r.center().x(),r.top())<<QPointF(r.right(),r.center().y())<<QPointF(r.center().x(),r.bottom())<<QPointF(r.left(),r.center().y());
   p.drawPolygon(d);
  }else{
   p.drawRoundedRect(r,3,3);
   p.setPen(Qt::black);p.drawText(r.adjusted(4,0,-2,0),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(item.label,Qt::ElideRight,int(r.width())-6));
  }
 }
 p.setPen(QPen(QColor(255,90,90),2));
 const double x=to_x(playhead_);p.drawLine(QPointF(x,0),QPointF(x,height()));
}

void TimelineView::mousePressEvent(QMouseEvent* e){
 const QPointF pos=e->position();
 for(auto it=items_.rbegin();it!=items_.rend();++it){
  if(item_rect(*it).adjusted(-2,-2,2,2).contains(pos)){
   selected_=dragging_=it->id;drag_start_=it->start;drag_offset_=to_time(pos.x())-it->start;
   update();emit item_selected(selected_);return;
  }
 }
 if(pos.x()>=header_){scrubbing_=true;playhead_=to_time(pos.x());update();emit playhead_moved(playhead_);}
}
void TimelineView::mouseMoveEvent(QMouseEvent* e){
 if(scrubbing_){playhead_=to_time(e->position().x());update();emit playhead_moved(playhead_);return;}
 if(!dragging_)return;
 for(auto& item:items_)if(item.id==dragging_){item.start=std::max(0.0,to_time(e->position().x())-drag_offset_);break;}
 update();
}
void TimelineView::mouseReleaseEvent(QMouseEvent*){
 scrubbing_=false;
 if(!dragging_)return;
 const auto id=dragging_;dragging_=0;
 for(const auto& item:items_)if(item.id==id&&std::abs(item.start-drag_start_)>1e-6)emit item_moved(id,item.start);
}

// ---------------------------------------------------------------- Texture
TexturePreview::TexturePreview(QWidget* parent):QWidget(parent){setMinimumSize(200,200);setAttribute(Qt::WA_OpaquePaintEvent);}
void TexturePreview::paintEvent(QPaintEvent*){
 QPainter p(this);
 const int cell=12;
 for(int y=0;y<height();y+=cell)for(int x=0;x<width();x+=cell)
  p.fillRect(x,y,cell,cell,((x/cell+y/cell)%2)?QColor(46,48,56):QColor(36,38,46));
 if(image_.isNull()){p.setPen(QColor(200,205,215));p.drawText(rect(),Qt::AlignCenter,tr("Select an image asset"));return;}
 const double fit=std::min(double(width())/(image_.width()*tiles_),double(height())/(image_.height()*tiles_))*zoom_;
 const QSizeF tile(image_.width()*fit,image_.height()*fit);
 const QPointF origin((width()-tile.width()*tiles_)/2,(height()-tile.height()*tiles_)/2);
 p.setRenderHint(QPainter::SmoothPixmapTransform,fit<1);
 for(int y=0;y<tiles_;++y)for(int x=0;x<tiles_;++x)
  p.drawImage(QRectF(origin+QPointF(x*tile.width(),y*tile.height()),tile),image_);
 p.setPen(QColor(230,230,235));
 p.drawText(QRectF(6,4,width()-12,18),Qt::AlignLeft,QStringLiteral("%1 x %2").arg(image_.width()).arg(image_.height()));
}

// ---------------------------------------------------------------- Native bridge
struct NativeViewport::Native {
#ifdef _WIN32
 Dx12Device device;
 Dx12Viewport viewport;
#endif
 bool active=false;
};

NativeViewport::NativeViewport(QWidget* parent):QWidget(parent),native_(new Native){
 setMinimumSize(320,180);
 status_=tr("QPainter preview");
}
NativeViewport::~NativeViewport(){stop_native();}

bool NativeViewport::native_active()const{return native_&&native_->active;}

QPaintEngine* NativeViewport::paintEngine()const{
 return native_active()?nullptr:QWidget::paintEngine();
}

bool NativeViewport::start_native(){
#ifdef _WIN32
 if(native_->active)return true;
 setAttribute(Qt::WA_NativeWindow);
 setAttribute(Qt::WA_PaintOnScreen);
 setAttribute(Qt::WA_NoSystemBackground);
 const auto hwnd=reinterpret_cast<HWND>(winId());
 const qreal dpr=devicePixelRatioF();
 const UINT w=UINT(std::max(1.0,width()*dpr)),h=UINT(std::max(1.0,height()*dpr));
 bool device=native_->device.start();
 QString adapter=tr("hardware");
 if(!device){device=native_->device.start_warp();adapter=tr("WARP software");}
 if(!device||!native_->viewport.start(native_->device,hwnd,w,h)){
  native_->viewport.stop();native_->device.stop();
  setAttribute(Qt::WA_PaintOnScreen,false);
  status_=tr("DX12 unavailable; using QPainter preview");emit status_changed(status_);update();
  return false;
 }
 native_->active=true;
 status_=tr("DX12 swap chain on editor window (%1 adapter)").arg(adapter);
 emit status_changed(status_);update();
 return true;
#else
 status_=tr("Native DX12 bridge is Windows-only; using QPainter preview");
 emit status_changed(status_);
 return false;
#endif
}

void NativeViewport::stop_native(){
#ifdef _WIN32
 if(!native_||!native_->active)return;
 native_->viewport.stop();native_->device.stop();native_->active=false;
 setAttribute(Qt::WA_PaintOnScreen,false);
 status_=tr("QPainter preview");emit status_changed(status_);
#endif
}

void NativeViewport::set_layers(const stage::StageConfig& config){
 layers_.clear();
 for(const auto& l:config.layers)if(!l.path.empty())
  layers_<<QStringLiteral("%1|%2").arg(QString::fromStdWString(l.path)).arg(l.depth);
 update();
}

void NativeViewport::resizeEvent(QResizeEvent* e){
 QWidget::resizeEvent(e);
#ifdef _WIN32
 if(native_->active){
  const qreal dpr=devicePixelRatioF();
  if(!native_->viewport.resize(native_->device,UINT(std::max(1.0,width()*dpr)),UINT(std::max(1.0,height()*dpr))))stop_native();
 }
#endif
}

void NativeViewport::paintEvent(QPaintEvent*){
#ifdef _WIN32
 if(native_->active){
  if(!native_->viewport.clear_frame(native_->device,true)){stop_native();update();return;}
  const double ms=native_->viewport.gpu_ms();
  if(ms>=0){const QString s=tr("DX12 frame %1 ms GPU").arg(ms,0,'f',3);if(s!=status_){status_=s;emit status_changed(status_);}}
  return;
 }
#endif
 QPainter p(this);
 p.fillRect(rect(),clear_);
 // Parallax layers as depth bands: deeper layers are darker and higher.
 int i=0;
 for(const auto& entry:layers_){
  const auto parts=entry.split('|');
  const double depth=parts.value(1).toDouble();
  const QColor c=QColor::fromHsv((200+i*37)%360,120,int(80+120*(1-depth)));
  const double top=height()*(0.25+0.5*(1-depth));
  p.fillRect(QRectF(0,top,width(),height()-top),QColor(c.red(),c.green(),c.blue(),120));
  p.setPen(QColor(230,230,235));
  p.drawText(QPointF(8,top+16),QFileInfo(parts.value(0)).fileName());
  ++i;
 }
 p.setPen(QColor(200,205,215));
 p.drawText(rect().adjusted(8,8,-8,-8),Qt::AlignRight|Qt::AlignTop,status_);
}

}
