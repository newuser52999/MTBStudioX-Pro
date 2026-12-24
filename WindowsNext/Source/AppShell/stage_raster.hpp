#pragma once
#include "studio_scene.hpp"

namespace mtb::studio {
// Fixed side camera. Interpolate inverse depth and shade once per triangle
// for machines where tracing the animated mesh is too expensive.
class Raster {
    struct Screen {float x,y,d;};
    std::vector<float> depth;
    std::vector<Pixel> backdrop;
    Camera cached{};
public:
    void draw(const Scene& scene,const Pixel* sky,std::vector<Pixel>& pixels){
        const auto& c=scene.camera;
        const int w=int(c.width),h=int(c.height);
        Kernel k(scene,sky);
        auto pack=[&](V v){return (k.encodeChannel(v.x)<<16)|(k.encodeChannel(v.y)<<8)|k.encodeChannel(v.z);};
        if(c.width!=cached.width||c.height!=cached.height||c.horizon!=cached.horizon||c.stage!=cached.stage){
            backdrop.resize(w*h);
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                float dz=y+.5f-c.horizon;
                if(dz<3)backdrop[y*w+x]=pack(k.skyAt(unit({c.focal,x+.5f-w*.5f,-dz})));
                else{
                    float distance=c.focal/dz;
                    float u=distance*1.4f,v=(x+.5f-w*.5f)*u/c.focal;
                    float seam=std::min(std::abs(u-std::round(u)),std::abs(v-std::round(v)));
                    float brightness=.8f+.16f*k.noiseAt(float(x),float(y));
                    if(seam<.009f&&distance<12)brightness*=.5f;
                    backdrop[y*w+x]=pack(lerp(V(.075f,.082f,.11f)*brightness,{.34f,.3f,.28f},saturate(distance*.012f)));
                }
            }
            cached=c;
        }
        pixels=backdrop;depth.assign(w*h,0.f);
        V eye(c.eyeX,c.eyeY,c.eyeZ),sun=k.sunVector(),fill=unit({-.67f,.45f,.42f});
        auto screen=[&](V v){
            v=v-eye;
            float d=1.f/std::max(.1f,v.x);
            return Screen{w*.5f+v.y*c.focal*d,c.horizon-v.z*c.focal*d,d};
        };
        auto triangle=[&](Screen a,Screen b,Screen t,Pixel color,bool shadow){
            int x0=std::max(0,int(std::min({a.x,b.x,t.x}))),x1=std::min(w-1,int(std::max({a.x,b.x,t.x})));
            int y0=std::max(0,int(std::min({a.y,b.y,t.y}))),y1=std::min(h-1,int(std::max({a.y,b.y,t.y})));
            float bx=b.x-a.x,by=b.y-a.y,tx=t.x-a.x,ty=t.y-a.y,det=bx*ty-by*tx;
            if(x0>x1||y0>y1||std::abs(det)<.001f)return;
            bx/=det;by/=det;tx/=det;ty/=det;
            for(int y=y0;y<=y1;++y){
                float u=(x0+.5f-a.x)*ty-(y+.5f-a.y)*tx,v=(y+.5f-a.y)*bx-(x0+.5f-a.x)*by;
                for(int x=x0;x<=x1;++x,u+=ty,v-=by){
                    if(u<0||v<0||u+v>1)continue;
                    int i=y*w+x;
                    if(shadow){
                        if(depth[i]==0)pixels[i]=(backdrop[i]&0xfefefeu)>>1;
                    }else{
                        float d=a.d+u*(b.d-a.d)+v*(t.d-a.d);
                        if(d>depth[i]){depth[i]=d;pixels[i]=color;}
                    }
                }
            }
        };
        auto floorPoint=[&](V p){return screen(p-sun*(p.z/sun.z));};
        for(const auto& f:scene.faces){
            V a=f.a,b=a+f.u,t=a+f.v;
            if(std::min({a.x,b.x,t.x})<eye.x+.1f)continue;
            if(a.z>.04f&&a.x<2.8f)
                triangle(floorPoint(a),floorPoint(b),floorPoint(t),0,true);
            V view=unit(eye-(a+b+t)*(1.f/3)),n=unit(cross(f.u,f.v));
            if(dot(n,view)<0)n=n*(-1);
            V rgb=k.faceColor(f);
            if(f.kind!=Light){
                V bounce=k.ambientLight({.69f,.7f,.75f},a,n,sun,0);
                rgb=k.surfaceLight(f,n,view,sun,{5.2f,3.17f,1.51f},bounce)+
                    k.surfaceLight(f,n,view,fill,{.86f,1.32f,1.75f},{0,0,0});
                if(f.kind==Metal||f.kind==Glass||f.kind==Lacquer){
                    V r=reflect(view*(-1),n);
                    rgb=lerp(rgb,r.z>0?k.skyAt(r):V(.07f,.06f,.09f),f.kind==Glass?.51f:.2f);
                }
            }
            triangle(screen(a),screen(b),screen(t),pack(rgb),false);
        }
    }
};
}
