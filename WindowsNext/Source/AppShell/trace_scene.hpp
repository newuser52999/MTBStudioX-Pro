#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mtb::trace {
using uint=std::uint32_t;
struct float3 {
    float x,y,z;
    float3()=default;
    constexpr float3(float a,float b,float c):x(a),y(b),z(c){}
    float3 operator+(float3 b)const{return {x+b.x,y+b.y,z+b.z};}
    float3 operator-(float3 b)const{return {x-b.x,y-b.y,z-b.z};}
    float3 operator*(float s)const{return {x*s,y*s,z*s};}
    float3 operator*(float3 b)const{return {x*b.x,y*b.y,z*b.z};}
    float axis(int a)const{return a==0?x:a==1?y:z;}
};
inline float dot(float3 a,float3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float3 cross(float3 a,float3 b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline float3 normalize(float3 v){return v*(1.f/std::sqrt(dot(v,v)));}
inline float3 min(float3 a,float3 b){return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)};}
inline float3 max(float3 a,float3 b){return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)};}
using std::min; using std::max; using std::abs; using std::sin; using std::sqrt; using std::floor;
inline float saturate(float a){return std::clamp(a,0.f,1.f);}
inline float3 lerp(float3 a,float3 b,float f){return a+(b-a)*f;}
inline float3 reflect(float3 a,float3 n){return a-n*(2.f*dot(a,n));}
struct Face {float3 a; uint paint; float3 u; uint kind; float3 v; uint material;};
struct Node {float3 lo; uint end; float3 hi; uint start; uint count,pad0,pad1,pad2;};
struct Camera {
    uint width,height,skyWidth,skyHeight;
    float eyeX,eyeY,eyeZ,lens;
    float cs,sn,focal,horizon;
    float amplitude,phase,frequency,sunX;
    uint nodeCount,samples,stage,pad1;
    float lampX,lampY,lampZ,lampPower;
    float3 upper; float probeWeight;
    float3 lower; float pad2;
};
static_assert(sizeof(Node)==48 && sizeof(Face)==48 && sizeof(Camera)==128);
enum Surface : uint { Structure, Paint, Glass, Light, Foliage, Metal, Fabric, Stone, Leather, Lacquer };
struct Material {
    float roughness,metallic;
    uint encode()const{
        return uint(saturate(roughness)*255+.5f)|(uint(saturate(metallic)*255+.5f)<<8);
    }
};
inline Material surface(Surface kind){
    switch(kind){
        case Paint:return {.27f,.35f};
        case Glass:return {.12f,.05f};
        case Metal:return {.25f,.93f};
        case Fabric:return {.87f,0};
        case Leather:return {.45f,0};
        case Stone:return {.65f,.025f};
        case Lacquer:return {.21f,.24f};
        default:return {.59f,.04f};
    }
}

// Nodes are preordered. A miss jumps past both children, avoiding a per-ray stack.
// Split by centroid bounds so long thin rails don't dominate the other axes.
struct Scene {
    Camera camera{};
    std::vector<Face> faces;
    std::vector<Node> nodes;
    void add(float3 a,float3 b,float3 c,uint paint,Surface kind,Material m={-1,0}){
        const auto n=cross(b-a,c-a);
        if(dot(n,n)>1.e-16f)faces.push_back({a,paint,b-a,kind,c-a,(m.roughness<0?surface(kind):m).encode()});
    }
    static float3 center(const Face& f){return f.a+(f.u+f.v)*(1.f/3);}
    void split(uint first,uint last){
        uint idx=uint(nodes.size());
        nodes.emplace_back();
        float3 lo=faces[first].a,hi=lo,cmin=center(faces[first]),cmax=cmin;
        for(uint i=first;i<last;++i){
            const auto& f=faces[i];
            lo=min(lo,min(f.a,min(f.a+f.u,f.a+f.v)));
            hi=max(hi,max(f.a,max(f.a+f.u,f.a+f.v)));
            cmin=min(cmin,center(f)); cmax=max(cmax,center(f));
        }
        uint count=last-first;
        if(count>5){
            const auto size=cmax-cmin;
            int axis=size.x>size.y?0:1;
            if(size.z>size.axis(axis))axis=2;
            uint mid=first+count/2;
            auto it=faces.begin();
            std::nth_element(it+first,it+mid,it+last,[axis](const Face& a,const Face& b){
                return center(a).axis(axis)<center(b).axis(axis);
            });
            split(first,mid);split(mid,last);
            count=0;
        }
        const float3 eps(.0001f,.0001f,.0001f);
        nodes[idx]={lo-eps,uint(nodes.size()),hi+eps,first,count,0,0,0};
    }
    void build(){
        nodes.clear();
        if(!faces.empty())split(0,uint(faces.size()));
        camera.nodeCount=uint(nodes.size());
    }
};

// The very same intersection and shading functions are compiled into cs_5_0.
struct Kernel {
    const Camera& cam;
    const Face* faces;
    const Node* nodes;
    const uint* sky;
    Kernel(const Scene& s,const uint* pixels):
        cam(s.camera),faces(s.faces.data()),nodes(s.nodes.data()),sky(pixels){}
    #define RT_CONST const
    #include "trace_kernel.inl"
    #undef RT_CONST
};

// Integrate a pair of cosine hemispheres at a representative point in the
// current scene. Keep the probe fixed in space during all passes of a photo.
inline void illuminate(Scene& scene,const uint* sky,float3 origin){
    Kernel k(scene,sky);
    Camera& c=scene.camera;
    const auto sun=k.sunVector();
    auto integral=[&](float z){
        float3 total(0,0,0);
        for(uint i=0;i<128;++i){
            const uint seed=(i+1)*0x9e3779b9u;
            total=total+k.indirect(origin,{0,0,z},sun,seed);
        }
        return total*(1.f/128);
    };
    c.upper=integral(1);
    c.lower=integral(-1);
    c.probeWeight=.74f;
}
}
