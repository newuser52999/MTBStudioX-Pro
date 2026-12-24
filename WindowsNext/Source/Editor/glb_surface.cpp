#include "glb_surface.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::editor {
namespace {
int wrap(int index,int size,int mode){
 if(mode==33071)return std::clamp(index,0,size-1);
 const int period=mode==33648?2*size:size;
 index=(index%period+period)%period;
 return index>=size?period-1-index:index;
}
}

QRgb GlbTexture::sample(double u,double v)const{
 const int w=image.width(),h=image.height();
 const auto coord=[](double x,int mode){
  return mode==33071?std::clamp(x,0.,1.):std::fmod(x,2.);
 };
 const auto pixel=[&](int x,int y){
  return reinterpret_cast<const QRgb*>(image.constScanLine(wrap(y,h,wrap_t)))[wrap(x,w,wrap_s)];
 };
 const double x=coord(u,wrap_s)*w,y=coord(v,wrap_t)*h;
 if(nearest)return pixel(int(std::floor(x)),int(std::floor(y)));
 const int i=int(std::floor(x-.5)),j=int(std::floor(y-.5));
 const double dx=x-.5-i,dy=y-.5-j;
 const auto a=pixel(i,j),b=pixel(i+1,j),c=pixel(i,j+1),d=pixel(i+1,j+1);
 const auto blend=[&](unsigned shift){
  const auto f=[&](QRgb rgb){return double((rgb>>shift)&255U);};
  return int(std::lerp(std::lerp(f(a),f(b),dx),std::lerp(f(c),f(d),dx),dy)+.5);
 };
 return qRgba(blend(16),blend(8),blend(0),blend(24));
}

GlbSurface::GlbSurface(QSize viewport):viewport_(viewport),
 factor_(std::min({1.,2048./std::max(1,viewport.width()),2048./std::max(1,viewport.height())})),
 image_(std::max(1,int(viewport.width()*factor_)),std::max(1,int(viewport.height()*factor_)),QImage::Format_ARGB32_Premultiplied),
 depths_(std::size_t(image_.width()*image_.height()),-1.e30){
 image_.fill(Qt::transparent);
}

bool GlbSurface::triangle(const GlbMesh& mesh,std::size_t face,Screen a,Screen b,Screen c,
                          double intensity,bool textures){
 const int w=image_.width(),h=image_.height();
 for(auto* p:{&a,&b,&c}){
  p->x*=factor_;p->y*=factor_;
  if(!std::isfinite(p->x)||!std::isfinite(p->y)||std::abs(p->x)>1.e8||std::abs(p->y)>1.e8)return false;
 }
 const double det=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
 if(std::abs(det)<1.e-6)return false;
 const int x0=std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
 const int y0=std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
 const int x1=std::min(w,int(std::ceil(std::max({a.x,b.x,c.x}))));
 const int y1=std::min(h,int(std::ceil(std::max({a.y,b.y,c.y}))));
 if(x0>=x1||y0>=y1)return false;
 const auto cost=std::size_t(x1-x0)*std::size_t(y1-y0);
 if(cost>budget_)return false;
 budget_-=cost;
 // Approximate transparent hair with screen-door coverage on the CPU.
 const auto part=std::lower_bound(mesh.parts.begin(),mesh.parts.end(),3*face,
    [](const GlbPart& item,std::size_t index){return item.first+item.count<=index;});
 const bool alpha=part!=mesh.parts.end()&&part->alpha!=GlbAlpha::Opaque;
 const auto base=mesh.colors[face];
 const auto shade=[&](int value){return std::clamp(int(value*intensity),0,255);};
 const auto rgb=qRgb(shade(qRed(base)),shade(qGreen(base)),shade(qBlue(base)));
 const int slot=(textures||alpha)&&!mesh.texture_ids.empty()?mesh.texture_ids[face]:-1;
 const auto* texture=slot<0?nullptr:&mesh.textures[std::size_t(slot)];
 QVector2D ta,tb,tc;
 if(texture){
  ta=mesh.uv[mesh.indices[3*face]];tb=mesh.uv[mesh.indices[3*face+1]];tc=mesh.uv[mesh.indices[3*face+2]];
 }
 for(int y=y0;y<y1;++y){
  auto* row=reinterpret_cast<QRgb*>(image_.scanLine(y));
  for(int x=x0;x<x1;++x){
   const double u=((x+.5-a.x)*(c.y-a.y)-(y+.5-a.y)*(c.x-a.x))/det;
   const double v=((y+.5-a.y)*(b.x-a.x)-(x+.5-a.x)*(b.y-a.y))/det;
   if(u<0||v<0||u+v>1)continue;
   const double z=a.z+u*(b.z-a.z)+v*(c.z-a.z);
   auto& nearest=depths_[std::size_t(y*w+x)];
   if(z<=nearest)continue;

   const double f=(1-u-v)*a.inv_w,g=u*b.inv_w,k=v*c.inv_w;
   const auto color=!texture?qRgb(255,255,255):texture->sample((f*ta.x()+g*tb.x()+k*tc.x())/(f+g+k),
                                     (f*ta.y()+g*tb.y()+k*tc.y())/(f+g+k));
   if(alpha){
    const float coverage=part->base[3]*float(qAlpha(color))/255.f;
    if(part->alpha==GlbAlpha::Mask?coverage<part->cutoff:
       coverage<=float((x*13+y*7)%16)/16.f)continue;
   }
   nearest=z;drawn_=true;
   if(!textures||!texture){row[x]=rgb;continue;}
   row[x]=qRgb(shade(qRed(color)*qRed(base)/255),shade(qGreen(color)*qGreen(base)/255),
               shade(qBlue(color)*qBlue(base)/255));
  }
 }
 return true;
}

bool GlbSurface::present(QPainter& painter)const{
 painter.drawImage(QRect(QPoint(0,0),viewport_),image_);
 return drawn_;
}
}
