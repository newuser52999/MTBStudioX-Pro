#include "shell_widgets.hpp"
#include <initializer_list>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <cmath>

namespace mtb::editor {
namespace {
// Draw in a shared 24-unit grid. Paths and stroke widths scale together.
bool draw_symbol(QPainter& p,char16_t id){
 using namespace glyph;
 auto line=[&](std::initializer_list<QPointF> pts){p.drawPolyline(pts.begin(),int(pts.size()));};
 auto box=[&](int x,int y,int w,int h){p.drawRoundedRect(QRectF(x,y,w,h),1.6,1.6);};
 auto ring=[&](int x,int y,int r){p.drawEllipse(QPointF(x,y),r,r);};
 switch(id){
 case search: ring(10,10,7);line({{15,15},{21,21}});break;
 case home: line({{2,11},{12,3},{22,11}});line({{5,9},{5,21},{10,21},{10,14},{14,14},{14,21},{19,21},{19,9}});break;
 case game:{
  QPainterPath pad;pad.moveTo(8,6);pad.lineTo(16,6);
  pad.cubicTo(21,6,24,19,20,19);pad.lineTo(16,16);pad.lineTo(8,16);
  pad.lineTo(4,19);pad.cubicTo(0,19,3,6,8,6);p.drawPath(pad);
  p.drawLine(6,11,10,11);p.drawLine(8,9,8,13);p.drawPoint(15,12);p.drawPoint(18,10);break;}
 case cube: line({{12,2},{21,7},{21,17},{12,22},{3,17},{3,7},{12,2}});
  line({{3,7},{12,12},{21,7}});p.drawLine(12,12,12,22);break;
 case motion: line({{10,4},{22,12},{10,20},{10,4}});p.drawLine(3,9,6,9);p.drawLine(2,15,6,15);break;
 case movie: box(3,5,18,15);p.drawLine(3,10,21,10);for(int x:{6,12,18})p.drawLine(x,5,x-3,10);break;
 case audio: for(int x=0;x<5;++x){const int h[]={3,6,10,5,2};p.drawLine(4+x*4,12-h[x],4+x*4,12+h[x]);}break;
 case code: line({{7,7},{2,12},{7,17}});line({{17,7},{22,12},{17,17}});p.drawLine(14,4,10,20);break;
 case ai: line({{10,4},{12.5,10.5},{19,13},{12.5,15.5},{10,22},{7.5,15.5},{1.5,13},{7.5,10.5},{10,4}});
  p.drawLine(19,2,19,8);p.drawLine(16,5,22,5);break;
 case build: line({{6,9},{12,3},{18,9}});p.drawLine(12,3,12,16);line({{3,14},{3,21},{21,21},{21,14}});break;
 case character: ring(12,7,4);p.drawArc(QRectF(4,14,16,14),0,2880);break;
 case assets: for(int x:{3,14})for(int y:{3,14})box(x,y,7,7);break;
 case texture: box(3,3,18,18);ring(8,8,1);line({{3,18},{9,12},{13,16},{17,11},{21,15}});break;
 case stage: line({{2,8},{12,3},{22,8},{12,13},{2,8}});for(int y:{12,16})line({{2.,double(y)},{12.,y+5.},{22.,double(y)}});break;
 case world: ring(12,12,9);p.drawEllipse(QRectF(8,3,8,18));p.drawLine(3,12,21,12);break;
 case voice: box(9,2,6,12);p.drawArc(QRectF(5,4,14,14),0,-2880);p.drawLine(12,18,12,22);break;
 case clone: box(8,8,13,13);line({{4,16},{3,16},{3,3},{16,3},{16,4}});break;
 case folder: line({{3,20},{3,5},{10,5},{12,8},{21,8},{21,20},{3,20}});p.drawLine(3,12,21,12);break;
 case save: line({{3,3},{17,3},{21,7},{21,21},{3,21},{3,3}});box(7,13,10,8);p.drawLine(8,4,8,8);break;
 case eye:{QPainterPath path;path.moveTo(2,12);path.cubicTo(7,3,17,3,22,12);path.cubicTo(17,21,7,21,2,12);p.drawPath(path);ring(12,12,3);break;}
 case repair: line({{21,8},{17,11},{13,7},{16,3},{11,4},{9,8},{10,11},{3,18},{6,21},{13,14},{16,15},{20,13},{21,8}});break;
 case layout: box(3,4,18,16);p.drawLine(3,9,21,9);p.drawLine(10,9,10,20);break;
 case diagnostics: line({{2,13},{7,13},{10,4},{14,20},{17,11},{19,13},{22,13}});break;
 case backup: p.drawArc(QRectF(3,3,18,18),160*16,-305*16);line({{3,4},{3,10},{9,10}});line({{12,7},{12,12},{16,14}});break;
 case engine: box(6,6,12,12);box(10,10,4,4);for(int i=0;i<4;++i){for(int x:{9,15})p.drawLine(x,3,x,6);p.translate(24,0);p.rotate(90);}break;
 case check: line({{3,12},{9,18},{21,5}});break;
 case settings: for(int i=0;i<3;++i){int x=i==1?15:9,y=5+7*i;p.drawLine(3,y,x-3,y);ring(x,y,2);p.drawLine(x+3,y,21,y);}break;
 case blueprint: box(2,9,6,6);box(16,3,6,6);box(16,15,6,6);line({{16,6},{12,6},{12,18},{16,18}});p.drawLine(8,12,12,12);break;
 default:return false;
 }
 return true;
}
}

QIcon glyph_icon(char16_t code,const QColor& color,int size){
 QIcon icon;
 for(int scale:{1,2,3}){
  QPixmap image(size*scale,size*scale);
  image.setDevicePixelRatio(scale);
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size/24.,size/24.);
  p.setPen(QPen(color,1.9,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
  if(!draw_symbol(p,code))return {};
  p.end();
  icon.addPixmap(image);
 }
 return icon;
}

void LogoMark::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 const QPointF c(width()/2.0,height()/2.0);const double r=width()/2.0-2;
 QPainterPath hex;
 for(int i=0;i<6;++i){
  constexpr double pi=3.14159265358979323846;
  const double a=pi/3*i-pi/2;
  const QPointF pt=c+QPointF(r*std::cos(a),r*std::sin(a));
  if(i==0)hex.moveTo(pt);else hex.lineTo(pt);
 }
 hex.closeSubpath();
 QLinearGradient g(0,0,width(),height());g.setColorAt(0,QColor(56,189,248));g.setColorAt(0.5,QColor(124,77,255));g.setColorAt(1,QColor(217,70,239));
 p.setPen(QPen(QBrush(g),2.5));p.setBrush(QColor(14,18,40));p.drawPath(hex);
 QFont f=font();f.setBold(true);f.setPixelSize(15);p.setFont(f);
 p.setPen(QPen(QBrush(g),1));
 QPainterPath text;text.addText(0,0,f,QStringLiteral("M"));
 const QRectF b=text.boundingRect();
 p.translate(c.x()-b.center().x(),c.y()-b.center().y());
 p.fillPath(text,QBrush(g));
}

void Pill::set(const QString& text,const char* state,const QString& tooltip){
 setText(text);setToolTip(tooltip);
 if(property("state").toString()!=QLatin1String(state)){
  setProperty("state",QString::fromLatin1(state));
  style()->unpolish(this);style()->polish(this);
 }
}
}
