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
 else if(mode==FitMode::contain){double s=(std::min)(vw/iw,vh/ih);double w=iw*s,h=ih*s;r.destination={(vw-w)*0.5,(vh-h)*0.5,w,h};}
 else if(mode==FitMode::cover){r.destination={0,0,vw,vh};double imageAspect=iw/ih,viewAspect=vw/vh;if(imageAspect>viewAspect){double visible=viewAspect/imageAspect;r.source={(1-visible)*0.5,0,visible,1};}else{double visible=imageAspect/viewAspect;r.source={0,(1-visible)*0.5,1,visible};}}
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
