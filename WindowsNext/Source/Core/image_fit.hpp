#pragma once
#include <algorithm>
#include <cmath>
namespace mtb::images {
enum class FitMode { contain, cover, stretch };
struct Rect { double x=0,y=0,width=0,height=0; };
struct UvRect { double u=0,v=0,width=1,height=1; };
struct FitResult { Rect destination; UvRect source; };
inline bool fit_image(double iw,double ih,double vw,double vh,FitMode mode,FitResult& out){
 if(!std::isfinite(iw)||!std::isfinite(ih)||!std::isfinite(vw)||!std::isfinite(vh)||iw<=0||ih<=0||vw<=0||vh<=0)return false;
 FitResult r;
 if(mode==FitMode::stretch){r.destination={0,0,vw,vh};}
 else if(mode==FitMode::contain||mode==FitMode::cover){
  // Scale mantissas separately so intermediate aspect ratios or scale factors
  // cannot overflow or underflow when the final rectangle is representable.
  const auto ratio=[](double a,double b,double c,double d){
   int ea=0,eb=0,ec=0,ed=0;
   const double ma=std::frexp(a,&ea),mb=std::frexp(b,&eb);
   const double mc=std::frexp(c,&ec),md=std::frexp(d,&ed);
   return std::scalbn((ma*mb)/(mc*md),ea+eb-ec-ed);
  };
  const double aspect=ratio(vw,ih,vh,iw);
  if(mode==FitMode::contain){
   const double w=aspect<=1.0?vw:(std::min)(vw,ratio(vh,iw,ih,1.0));
   const double h=aspect<1.0?(std::min)(vh,ratio(vw,ih,iw,1.0)):vh;
   r.destination={(vw-w)*0.5,(vh-h)*0.5,w,h};
  }else{
   r.destination={0,0,vw,vh};
   if(aspect<=1.0){r.source={(1-aspect)*0.5,0,aspect,1};}
   else{
    const double visible=(std::min)(1.0,ratio(vh,iw,vw,ih));
    r.source={0,(1-visible)*0.5,1,visible};
   }
  }
 }
 else return false;
 if(!std::isfinite(r.destination.x)||!std::isfinite(r.destination.y)||
    !std::isfinite(r.destination.width)||!std::isfinite(r.destination.height)||
    r.destination.width<=0||r.destination.height<=0||
    !std::isfinite(r.source.u)||!std::isfinite(r.source.v)||
    !std::isfinite(r.source.width)||!std::isfinite(r.source.height)||
    r.source.width<=0||r.source.height<=0)return false;
 out=r;return true;
}
}
