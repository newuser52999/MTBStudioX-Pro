#pragma once
#include "cinema_scene.hpp"
#include "cinema_materials.hpp"
#include <QDataStream>
#include <QFile>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace mtb::editor::cinema {
inline constexpr auto portraitCredit=
 "Adapted LPS Head by Lee Perry-Smith, Infinite-Realities, © I-R Entertainment Ltd. "
 "CC BY 3.0 https://creativecommons.org/licenses/by/3.0/ "
 "https://casual-effects.com/g3d/data10/research/model/lpshead/info.js "
 "Cropped, reshaped, rigged and fitted with eyes, hair and clothing.";

// The embedded scan has been cropped below the neck. Measurements below
// are in the scan's own coordinate system until attached to the head joint.
inline bool fit_portrait(Scene& scene){
 using V=QVector3D;
 QFile file(":/editor/portrait.mesh");
 if(!file.open(QIODevice::ReadOnly))return false;
 QDataStream input(&file);
 input.setByteOrder(QDataStream::LittleEndian);
 input.setFloatingPointPrecision(QDataStream::SinglePrecision);
 quint32 count,indexCount;
 input>>count>>indexCount;
 if(count!=8602||indexCount!=49323)return false;
 const auto& r=scene.recipe;
 const float s=scene.scale;
 const V pivot=scene.joints[5].bind+V(0,-.093f,.004f)*s;
 const V stretch(.049f*r.faceWidth,.051f*r.faceHeight,.049f);
 auto remap=[&](V p){
  const float jaw=std::clamp(1.1f-p.y(),0.f,1.f);
  // Tuck the base of the neck inside the padded collar.
  const float neck=std::clamp((-p.y()-.72f)*.84f,0.f,1.f);
  p.setX(p.x()*(1-.43f*neck));
  p.setZ(p.z()*(1-.35f*neck));
  p.setY(p.y()-.96f*neck);
  p.setX((p.x()+.08f)*(1.f+(.10f+r.jaw)*jaw));
  p.setZ(p.z()-.12f*std::max(0.f,p.z()-2.12f));
  return p;
 };
 auto add=[&](V p,V n,V color,Finish material){
  const auto id=std::size_t(material);
  scene.vertices.push_back({pivot+remap(p)*stretch*s,(n/stretch).normalized(),color,
                            5.f,float(id),surfaces[id].roughness});
 };
 // Skin uses the RGB slot for UV and occlusion. Other finishes use linear RGB.
 const auto start=quint32(scene.vertices.size());
 struct Sample {V p,n;};
 std::vector<Sample> samples(count);
 scene.skinStart=start;
 scene.blinkOffsets.reserve(count);
 auto hairline=[](V p){
  const float z=p.z(),x=std::abs(p.x()+.08f);
  float line=1.6f+std::clamp(z*1.06f,-1.35f,1.45f);
  if(x>1.3f)line=std::max(line,2.07f);
  return p.y()-line+.11f*std::sin(x*4.f);
 };
 for(auto& sample:samples){
  float x,y,z,nx,ny,nz,u,v;
  input>>x>>y>>z>>nx>>ny>>nz>>u>>v;
  // The eyelids share a UV seam inside each socket. Roll the upper
  // lid open, keeping the inner and outer corners attached.
  const V closed=remap({x,y,z});
  const float dx=(x-(x<0?-.704f:.567f))/.318f;
  const float lid=std::max(0.f,1-dx*dx);
  const float row=v*1024;
  if(lid>0&&y>1.38f&&y<2.03f&&z>1.45f){
   const float up=std::clamp(std::min((row-274)/17,(304-row)/5),0.f,1.f);
   const float down=std::clamp(std::min((row-304)/5,(325-row)/11),0.f,1.f);
   y+=(.174f*up-.022f*down)*lid;
   z-=.035f*lid*up;
  }
  scene.blinkOffsets.push_back((closed-remap({x,y,z}))*stretch*s);
  sample={{x,y,z},{nx,ny,nz}};
  const float root=r.hair?std::clamp(.5f+hairline(sample.p)*3.1f,0.f,1.f):0.f;
  add(sample.p,sample.n,{u,v,1-.97f*root},Finish::Skin);
 }
 std::vector<quint16> triangles(indexCount);
 for(auto& k:triangles){
  input>>k;
  if(k>=count)return false;
  scene.indices.push_back(start+k);
 }
 if(input.status()!=QDataStream::Ok)return false;

 // Corneal caps cover the recessed sockets. Dense sampling across the
 // iris retains a dark limbal ring and radial fibres in the GLB as well.
 for(int side:{-1,1}){
  const V center=side<0?V(-.686f,1.696f,1.561f):V(.536f,1.679f,1.525f);
  const auto base=quint32(scene.vertices.size());
  constexpr int slices=64,rings=32;
  add(center+V(0,0,.307f),{0,0,1},{.003f,.003f,.004f},Finish::Eye);
  for(int i=1;i<=rings;++i){
   const float a=i<=16?.028f*i:.448f+.075f*(i-16);
   for(int j=0;j<slices;++j){
    const float b=2*std::numbers::pi_v<float>*j/slices;
    V n(std::sin(a)*std::cos(b),std::sin(a)*std::sin(b),std::cos(a));
    V tint(.42f,.365f,.33f);
    if(i<=14)tint=V(.054f,.088f,.084f)*(.85f+.31f*std::sin(27*b+a*6)+.16f*std::cos(13*b));
    if(i==14||i==15)tint={.015f,.029f,.032f};
    if(i<=5)tint={.003f,.003f,.004f};
    tint*=std::clamp(.95f-.65f*n.y()-.44f*std::abs(n.x()),.22f,1.f);
    add(center+n*.307f,n,tint,Finish::Eye);
    const quint32 k=base+1+(i-1)*slices+j,l=base+1+(i-1)*slices+(j+1)%slices;
    auto& ix=scene.indices;
    if(i==1)ix.insert(ix.end(),{base,k,l});
    else ix.insert(ix.end(),{k-slices,k,l,k-slices,l,l-slices});
   }
  }
 }
 if(!r.hair)return true;
 // Deterministic tapered locks swept across the scalp. Sample by triangle
 // area so that sparse regions of the scan get the same coverage.
 std::mt19937 rng(117);
 auto rand01=[&](){return float(rng()&65535)/65535;};
 for(std::size_t i=0;i<triangles.size();i+=3){
  const auto& a=samples[triangles[i]];
  const auto& b=samples[triangles[i+1]];
  const auto& c=samples[triangles[i+2]];
  if(std::max({hairline(a.p),hairline(b.p),hairline(c.p)})<-.08f)continue;
  const float area=V::crossProduct(b.p-a.p,c.p-a.p).length()*.5f;
  const int locks=int(area*540+rand01());
  for(int j=0;j<locks;++j){
   float u=rand01(),v=rand01();
   if(u+v>1){u=1-u;v=1-v;}
   const V p=a.p*(1-u-v)+b.p*u+c.p*v;
   if(hairline(p)<.095f*(rand01()-.5f))continue;
   const V n=(a.n*(1-u-v)+b.n*u+c.n*v).normalized();
   const float top=std::clamp((p.y()-2.1f)*.82f,0.f,1.f);
   V flow(1.16f*top+.52f*(rand01()-.5f),-.6f+top,-1.f);
   flow=(flow-n*V::dotProduct(n,flow)).normalized();
   const V width=V::crossProduct(n,flow).normalized()*(.003f+.017f*rand01());
   const V tint=r.hairTint*(.16f+.44f*rand01());
   const float length=(.26f+.44f*top)*(.59f+.67f*rand01());
   const float lift=(.087f+.132f*top)*(.56f+.52f*rand01());
   const auto base=quint32(scene.vertices.size());
   for(int k=0;k<4;++k){
    float t=k/3.f;
    const V path=p+flow*(length*t)+n*(lift*std::sin(t*2.72f)-.009f);
    const V normal=(n+flow*(1.1f*t-.52f)).normalized();
    const V color=tint*(.26f+.7f*t);
    for(float side:{-1.f,1.f})add(path+width*(((.43f+2.8f*t)*(1-.98f*t))*side),normal,color,Finish::Hair);
    if(k){
     const auto q=base+(k-1)*2;
     scene.indices.insert(scene.indices.end(),{q,q+2,q+1,q+1,q+2,q+3});
    }
   }
  }
 }
 return true;
}
}
