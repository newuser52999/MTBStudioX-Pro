#include "fight_arena.hpp"
#include <QDir>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>

namespace mtb::editor::arena {
View view_for(double c1,double c2){
 View v;
 v.width=std::clamp(std::abs(c1-c2)+160,min_window,arena_units);
 v.left=std::clamp((c1+c2)/2-v.width/2,0.0,arena_units-v.width);
 v.zoom=arena_units/v.width;v.camera=px_per_unit*v.left;
 return v;
}
double to_view_x(double x,const View& v,double viewWidth){return (x-v.left)*v.zoom*viewWidth/arena_units;}

namespace {
QColor mixc(QColor a,QColor b,double t){return QColor::fromRgbF(a.redF()+(b.redF()-a.redF())*t,a.greenF()+(b.greenF()-a.greenF())*t,a.blueF()+(b.blueF()-a.blueF())*t,1);}
struct Layer { QImage image; double depth,y; };
// A layer wide enough for the parallax travel at its depth, left edge placed so
// both camera limits are covered.
Layer blank(double depth,double y,int height){
 const int width=int(std::ceil(logical_width+2*480*depth))+16;
 QImage img(width,height,QImage::Format_ARGB32_Premultiplied);img.fill(Qt::transparent);
 return {img,depth,y};
}
}

bool generate(const QString& folder,stage::StageConfig& out,QString& error){
 QDir dir(folder);
 if(!dir.mkpath(".")){error=QObject::tr("Cannot create %1").arg(folder);return false;}
 QRandomGenerator rng(0x45524745u); // fixed seed: the same arena every time
 std::vector<Layer> layers;
 const QColor skyTop(14,10,34),skyLow(196,92,58),rockFar(120,70,88),rockNear(38,22,30);
 { // 0: sky
  Layer l=blank(0,0,int(logical_height*0.9));QPainter p(&l.image);
  QLinearGradient g(0,0,0,l.image.height());g.setColorAt(0,skyTop);g.setColorAt(0.75,skyLow);g.setColorAt(1,QColor(240,150,80));
  p.fillRect(l.image.rect(),g);layers.push_back(l);
 }
 for(int i=0;i<3;++i){ // 1-3: stars and haze
  Layer l=blank(0.02+0.02*i,0,int(logical_height*0.5));QPainter p(&l.image);p.setPen(Qt::NoPen);
  for(int k=0;k<220;++k){p.setBrush(QColor(255,240,220,40+rng.bounded(120)));const double r=0.6+rng.generateDouble()*1.6;
   p.drawEllipse(QPointF(rng.bounded(l.image.width()),rng.bounded(l.image.height()*(0.4+0.2*i))),r,r);}
  layers.push_back(l);
 }
 for(int i=0;i<40;++i){ // 4-43: canyon ridges, far (pale, high) to near (dark, low)
  const double t=i/39.0,depth=0.08+0.62*t;
  const int h=int(120+260*t);const double top=logical_height*(0.36+0.30*t);
  Layer l=blank(depth,top-h*0.35,h+int(h*0.35));QPainter p(&l.image);p.setRenderHint(QPainter::Antialiasing);
  QPainterPath path;path.moveTo(0,l.image.height());
  const double freq=0.004+0.004*rng.generateDouble(),amp=h*(0.25+0.2*rng.generateDouble()),phase=rng.generateDouble()*6.28;
  for(int x=0;x<=l.image.width();x+=8){
   const double y=h*0.35+amp*(0.5+0.5*std::sin(x*freq+phase))*(0.6+0.4*std::sin(x*freq*3.7+phase*2))+rng.bounded(6);
   path.lineTo(x,y);
  }
  path.lineTo(l.image.width(),l.image.height());path.closeSubpath();
  const QColor c=mixc(rockFar,rockNear,t);
  QLinearGradient g(0,0,0,l.image.height());g.setColorAt(0,c.lighter(115+int(20*(1-t))));g.setColorAt(1,c.darker(120));
  p.fillPath(path,g);
  layers.push_back(l);
 }
 for(int i=0;i<12;++i){ // 44-55: stone pillars and lantern chains
  const double t=i/11.0,depth=0.72+0.18*t;
  Layer l=blank(depth,logical_height*0.30,int(logical_height*0.55));QPainter p(&l.image);p.setRenderHint(QPainter::Antialiasing);
  const int count=2+rng.bounded(2);
  for(int k=0;k<count;++k){
   const double x=rng.bounded(l.image.width()),w=30+40*t;
   p.setPen(Qt::NoPen);p.setBrush(mixc(QColor(70,40,50),QColor(30,18,24),t));
   p.drawRect(QRectF(x,l.image.height()*0.2,w,l.image.height()*0.8));
   p.setBrush(QColor(255,170,70,210));p.drawEllipse(QPointF(x+w/2,l.image.height()*0.18),6+4*t,8+5*t); // lantern
   p.setPen(QPen(QColor(40,25,30),2));p.drawLine(QPointF(x+w/2,l.image.height()*0.18),QPointF(x+w/2+140,l.image.height()*0.08));
  }
  layers.push_back(l);
 }
 for(int i=0;i<7;++i){ // 56-62: near boulders along the floor line
  const double t=i/6.0,depth=0.9+0.09*t;
  Layer l=blank(depth,floor_y-120-20*t,160);QPainter p(&l.image);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
  for(int k=0;k<5;++k){const double x=rng.bounded(l.image.width()),w=80+rng.bounded(160);
   p.setBrush(mixc(QColor(60,34,40),QColor(26,14,18),t));p.drawEllipse(QRectF(x,160-50-rng.bounded(50),w,120));}
  layers.push_back(l);
 }
 { // 63: arena floor, tracks the camera
  Layer l=blank(1,floor_y,int(logical_height-floor_y)+4);QPainter p(&l.image);
  QLinearGradient g(0,0,0,l.image.height());g.setColorAt(0,QColor(96,70,62));g.setColorAt(1,QColor(40,28,26));
  p.fillRect(l.image.rect(),g);
  p.setPen(QPen(QColor(130,96,80),3));for(int x=0;x<l.image.width();x+=160)p.drawLine(x,0,x-60,l.image.height());
  layers.push_back(l);
 }
 if(layers.size()!=64){error=QObject::tr("Arena has %1 layers, expected 64").arg(layers.size());return false;}
 stage::StageConfig c;
 for(std::size_t i=0;i<64;++i){
  const auto file=dir.absoluteFilePath(QStringLiteral("layer-%1.png").arg(int(i),2,10,QChar('0')));
  if(!layers[i].image.save(file,"PNG")){error=QObject::tr("Cannot write %1").arg(file);return false;}
  // x <= 0 and x + width >= 1920 (see fight_arena.hpp); the extra width
  // keeps the art from ending exactly at the view edge.
  c.layers[i]={file.toStdWString(),layers[i].depth,-480*layers[i].depth-8,layers[i].y,true};
 }
 if(!stage::valid_config(c)){error=QObject::tr("The arena layer settings are not valid.");return false;}
 out=c;return true;
}
}
