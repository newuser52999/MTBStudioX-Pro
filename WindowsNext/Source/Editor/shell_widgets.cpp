#include "shell_widgets.hpp"
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <cmath>

namespace mtb::editor {
namespace {
QString glyph_family(){
 static const QString family=[]{
  const auto families=QFontDatabase::families();
  for(const char* f:{"Segoe Fluent Icons","Segoe MDL2 Assets"})if(families.contains(QString::fromLatin1(f)))return QString::fromLatin1(f);
  return QString();
 }();
 return family;
}
}

bool glyph_font_available(){return !glyph_family().isEmpty();}

QIcon glyph_icon(char16_t code,const QColor& color,int size){
 const QString family=glyph_family();
 if(family.isEmpty())return {};
 QIcon icon;
 for(const qreal scale:{1.0,2.0}){
  QPixmap pixmap(int(size*scale),int(size*scale));pixmap.setDevicePixelRatio(scale);pixmap.fill(Qt::transparent);
  QPainter p(&pixmap);
  QFont font(family);font.setPixelSize(int(size*0.8));
  p.setFont(font);p.setPen(color);
  p.drawText(QRectF(0,0,size,size),Qt::AlignCenter,QString(QChar(code)));
  icon.addPixmap(pixmap);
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
