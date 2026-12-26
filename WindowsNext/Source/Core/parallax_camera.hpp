#pragma once
#include <algorithm>
#include <cmath>
namespace mtb::parallax {
struct Camera {
 double x=0,y=0,zoom=1;
 bool pan(double dx,double dy){
  if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(x+dx)||!std::isfinite(y+dy))return false;
  x+=dx;y+=dy;return true;
 }
 bool set_zoom(double value,double min=0.1,double max=8.0){
  if(!std::isfinite(value)||!std::isfinite(min)||!std::isfinite(max)||min<=0||max<min||value<min||value>max)return false;
  zoom=value;return true;
 }
 bool zoom_at(double value,double anchor_x,double anchor_y,double min=0.1,double max=8.0){
  if(!std::isfinite(anchor_x)||!std::isfinite(anchor_y)||!std::isfinite(value)||!std::isfinite(min)||!std::isfinite(max)||min<=0||max<min||value<min||value>max||!std::isfinite(zoom)||zoom<=0)return false;
  // Identity zoom must preserve position even when anchor subtraction loses
  // precision or overflows. Validate stored position before accepting it.
  if(value==zoom)return std::isfinite(x)&&std::isfinite(y);
  const double ratio=value/zoom;
  const double nx=anchor_x-(anchor_x-x)*ratio,ny=anchor_y-(anchor_y-y)*ratio;
  if(!std::isfinite(nx)||!std::isfinite(ny))return false;
  x=nx;y=ny;zoom=value;return true;
 }
 void reset(){x=0;y=0;zoom=1;}
};
}
