#pragma once
// Procedural outfit texture for Character Studio characters. The image is
// generated here from the character's own Top and Trim dyes, so it is an
// original asset with no external source. "none" keeps the legacy
// vertex-colour-only export byte for byte.
#include "character_style.hpp"
#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QStringList>
#include <cmath>

namespace mtb::editor::cinema {
inline const QStringList outfitPatterns{"none","chevron","check","stripes","tartan"};

inline QString outfit_pattern(const QJsonObject& appearance){
 const auto p=appearance.value("pattern").toString("none");
 return outfitPatterns.contains(p)?p:QStringLiteral("none");
}

// garment: 1 = top (Top dye), 2 = bottoms (Bottoms dye). Trim draws the pattern.
inline QImage outfit_texture(const character::CharacterModel& m,const QJsonObject& o,int garment=1){
 const auto pattern=outfit_pattern(o);
 QImage image(256,256,QImage::Format_RGB32);
 const QColor base=style::color(m,o,garment==2?style::bottom:style::top),trim=style::color(m,o,style::trim);
 image.fill(base);
 if(pattern=="none")return image;
 QPainter p(&image);
 p.setRenderHint(QPainter::Antialiasing,false);
 p.setPen(Qt::NoPen);
 // Seamless on both axes: every shape repeats on a 64-pixel lattice.
 if(pattern=="stripes"){
  p.setBrush(trim);
  for(int y=0;y<256;y+=64)p.drawRect(0,y+24,256,14);
 }else if(pattern=="check"){
  p.setBrush(base.darker(135));
  for(int y=0;y<256;y+=64)for(int x=0;x<256;x+=64){p.drawRect(x,y,32,32);p.drawRect(x+32,y+32,32,32);}
  p.setBrush(trim);
  for(int k=0;k<256;k+=64){p.drawRect(k+30,0,4,256);p.drawRect(0,k+30,256,4);}
 }else if(pattern=="tartan"){
  // Original sett (not a registered tartan): base ground, a darker and a
  // lighter band, thin Trim and pale lines, woven 2/2 twill so crossings mix.
  // The sett repeats every 128 px (twill every 4 px), so it tiles on both axes.
  const QColor dark=base.darker(160),light=base.lighter(135),pale=QColor(210,205,185);
  struct Band{int at,width;QColor c;};
  const Band sett[]{{0,22,dark},{40,14,light},{60,3,trim},{64,22,dark},{98,2,pale},{110,14,light}};
  QImage warp(256,256,QImage::Format_RGB32),weft(256,256,QImage::Format_RGB32);
  warp.fill(base);weft.fill(base);
  {QPainter a(&warp),b(&weft);a.setPen(Qt::NoPen);b.setPen(Qt::NoPen);
   for(int k=0;k<256;k+=128)for(const auto& band:sett){a.setBrush(band.c);a.drawRect(k+band.at,0,band.width,256);b.setBrush(band.c);b.drawRect(0,k+band.at,256,band.width);}}
  for(int y=0;y<256;++y){auto* row=reinterpret_cast<QRgb*>(image.scanLine(y));const auto* a=reinterpret_cast<const QRgb*>(warp.constScanLine(y));const auto* b=reinterpret_cast<const QRgb*>(weft.constScanLine(y));
   for(int x=0;x<256;++x)row[x]=(((x+y)/2)%2)?a[x]:b[x];} // 2/2 twill
 }else{ // chevron
  p.setBrush(trim);
  for(int y=-64;y<320;y+=64)for(int x=0;x<256;x+=64){
   const QPointF pts[]{{double(x),double(y+32)},{x+32.,double(y)},{x+64.,double(y+32)},
                       {x+64.,y+46.},{x+32.,y+14.},{double(x),y+46.}};
   p.drawPolygon(pts,6);
  }
 }
 // Fine woven grain, deterministic.
 p.setBrush(Qt::NoBrush);
 for(int y=0;y<256;y+=2){
  p.setPen(QColor(0,0,0,((y/2)%2)?10:0));
  p.drawLine(0,y,255,y);
 }
 return image;
}

inline QByteArray outfit_png(const character::CharacterModel& m,const QJsonObject& o,int garment=1){
 QByteArray bytes;
 QBuffer buffer(&bytes);
 buffer.open(QIODevice::WriteOnly);
 if(!outfit_texture(m,o,garment).save(&buffer,"PNG"))return {};
 return bytes;
}

// Identity of the outfit's texture inputs: "plain" without a pattern,
// otherwise a hash of both generated images. Stored in each patterned
// Studio GLB; a take is stale when its stamp differs from the current one.
inline QString outfit_signature(const character::CharacterModel& m,const QJsonObject& o){
 const auto pattern=outfit_pattern(o);
 if(pattern=="none")return QStringLiteral("plain");
 QCryptographicHash h(QCryptographicHash::Sha256);
 h.addData(pattern.toUtf8());h.addData(outfit_png(m,o,1));h.addData(outfit_png(m,o,2));
 return QString::fromLatin1(h.result().toHex().left(16));
}
}
