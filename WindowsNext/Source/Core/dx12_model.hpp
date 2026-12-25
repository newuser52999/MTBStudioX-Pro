#pragma once
#include "dx12_fence.hpp"
#include "model_texture.hpp"
#include "model_depth_cache.hpp"
#include "hdr_environment.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <cmath>
#include <cstring>
#include <vector>

namespace mtb::model {
struct FrameTimes {
 double depth=0,shade=0,copy=0;
 double milliseconds()const{return depth+shade+copy;}
};

// Offscreen target so that the same shaded mesh works in Qt docks, modal
// approval dialogs and widget captures. No continuous frame loop.
class Renderer {
 template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
 Dx12Device device_;
 Dx12Fence fence_;
 Ptr<ID3D12CommandAllocator> allocator_;
 Ptr<ID3D12GraphicsCommandList> list_;
 Ptr<ID3D12RootSignature> root_;
 Ptr<ID3D12PipelineState> pipeline_,shadowPipeline_,floorPipeline_,groundPipeline_;
 Ptr<ID3D12DescriptorHeap> shadowView_,shadowDepth_;
 Ptr<ID3D12Resource> shadow_,maps_,cameraDepth_,panorama_;
 Ptr<ID3D12DescriptorHeap> cameraDSV_;
 static constexpr UINT shadowSize=1024;
 Ptr<ID3D12DescriptorHeap> rtv_,dsv_;
 Ptr<ID3D12PipelineState> resolvePipeline_,skinPipeline_,diffusionPipeline_,lensPipeline_;
 Ptr<ID3D12Resource> scratch_,transport_;
 Ptr<ID3D12Resource> resolved_;
 D3D12_CPU_DESCRIPTOR_HANDLE resolvedRTV_{};

 UINT64 readbackBytes_=0;
 Ptr<ID3D12Resource> color_,depth_,readback_,vertices_;
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout_{};
 UINT count_=0,indexCount_=0,w_=0,h_=0;
 bool failed_=false;
 DepthCache cache_;
 DepthPasses passes_{};
 // Static assets are staged once. Keep the sources alive through the fence.
 Ptr<ID3D12Resource> vertexUpload_,mapUpload_,environmentUpload_;
 bool meshPending_=false,environmentPending_=false;
 unsigned copies_=0;
 void stage(Ptr<ID3D12Resource>& asset,Ptr<ID3D12Resource>& upload,D3D12_RESOURCE_STATES state){
  const auto desc=asset->GetDesc();
  D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
  Ptr<ID3D12Resource> local;
  if(FAILED(device_.device()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
       D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&local))))return; // upload remains usable
  list_->CopyBufferRegion(local.Get(),0,asset.Get(),0,desc.Width);
  D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition={local.Get(),0,D3D12_RESOURCE_STATE_COPY_DEST,state};
  list_->ResourceBarrier(1,&barrier);
  upload=std::move(asset);asset=std::move(local);++copies_;
 }
 // Bound to the direct queue. Only allocated on a timing request.
 Ptr<ID3D12QueryHeap> queries_;
 Ptr<ID3D12Resource> ticks_;
 UINT64 frequency_=0;
 FrameTimes times_{};
 bool startTiming(){
  if(queries_)return true;
  D3D12_QUERY_HEAP_DESC desc{};desc.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;desc.Count=4;
  return SUCCEEDED(device_.queue()->GetTimestampFrequency(&frequency_))&&frequency_&&
   buffer(4*sizeof(UINT64),false,ticks_)&&
   SUCCEEDED(device_.device()->CreateQueryHeap(&desc,IID_PPV_ARGS(&queries_)));
 }
 void readTiming(){
  void* ptr=nullptr;D3D12_RANGE read{0,4*sizeof(UINT64)};
  if(FAILED(ticks_->Map(0,&read,&ptr)))return;
  UINT64 t[4];std::memcpy(t,ptr,sizeof t);
  D3D12_RANGE none{0,0};ticks_->Unmap(0,&none);
  if(t[0]<=t[1]&&t[1]<=t[2]&&t[2]<=t[3]){
   const double ms=1000./double(frequency_);
   times_={double(t[1]-t[0])*ms,double(t[2]-t[1])*ms,double(t[3]-t[2])*ms};
  }
 }
 static constexpr char shader[]=R"hlsl(
cbuffer Camera : register(b0) {
 float4 rotation; // cos/sin yaw, cos/sin pitch
 float4 lens;     // focal scale and pan in clip coordinates
 float4 frame;    // distance, ground height, light x, shadow pass
 float metalOverride,shadows,aoEnabled,skin;
 float panoramaEnabled,exposure,envCos,envSin;
 uint skinMaterial;
 float contacts,scatterLength,focusDistance;
 float apertureRadius;
};
struct InputVertex {float3 pos:POSITION; float3 rgb:COLOR; float2 mr:TEXCOORD; uint2 maps:TEXCOORD1; float scale:TEXCOORD2; float2 uv:TEXCOORD3; float3 normal:NORMAL; uint2 packedMaps:TEXCOORD4; float strength:TEXCOORD5; uint materialId:TEXCOORD6;};
struct P {float4 pos:SV_POSITION; float3 view:TEXCOORD0; float3 rgb:COLOR; float2 mr:TEXCOORD1;
 float2 uv:TEXCOORD2; nointerpolation uint2 maps:TEXCOORD3;
 float scale:TEXCOORD4; float3 lightPos:TEXCOORD5; float3 normal:TEXCOORD6;
 nointerpolation uint2 packedMaps:TEXCOORD7; float strength:TEXCOORD8; nointerpolation uint materialId:TEXCOORD9;
};
ByteAddressBuffer texels:register(t0);
Texture2D<float> depths:register(t1);
Texture2D<float> cameraDepth:register(t2);
ByteAddressBuffer panorama:register(t3);

// 256x128 linear RGB pyramid. Longitude wraps, latitude clamps at the poles.
float3 hdrPixel(uint offset,int2 size,int2 xy){
 xy.x=(xy.x+size.x)%size.x;xy.y=clamp(xy.y,0,size.y-1);
 return asfloat(panorama.Load3(offset+12*(xy.y*size.x+xy.x)));
}
float3 hdrLevel(float2 uv,uint level){
 int2 size=int2(256,128)>>level;
 uint offset=(32768-size.x*size.y)*16;
 float2 coord=uv*size-.5;
 int2 xy=int2(floor(coord));float2 f=frac(coord);
 return lerp(lerp(hdrPixel(offset,size,xy),hdrPixel(offset,size,xy+int2(1,0)),f.x),
             lerp(hdrPixel(offset,size,xy+int2(0,1)),hdrPixel(offset,size,xy+1),f.x),f.y);
}
float3 hdr(float3 direction,float lod){
 float2 uv=float2(.5+atan2(direction.x,direction.z)/6.2831853,acos(clamp(direction.y,-1,1))/3.14159265);
 uint level=(uint)clamp(lod,0,6);
 return lerp(hdrLevel(uv,level),hdrLevel(uv,level+1),saturate(lod-level));
}

float3 orientEnvironment(float3 direction){
 return float3(envCos*direction.x+envSin*direction.z,direction.y,envCos*direction.z-envSin*direction.x);
}
float3 diffuseLight(float3 n){
 // The packed coefficients follow the last RGB mip.
 float basis[9]={1,n.x,n.y,n.z,n.x*n.y,n.y*n.z,n.x*n.z,n.x*n.x-n.y*n.y,3*n.z*n.z-1};
 float3 irradiance=0;
 [unroll] for(int i=0;i<9;++i)
  irradiance+=basis[i]*asfloat(panorama.Load3(131070*4+i*12));
 return max(irradiance,0);
}
// Reconstruct neighbouring positions from the same perspective projection
// as the color pass. Reject silhouettes and distant, unrelated surfaces.
float accessibility(P p,float3 N){
 if(aoEnabled==0)return 1;
 uint w,h;cameraDepth.GetDimensions(w,h);
 float2 size=float2(w,h);
 float radius=clamp(.085*lens.x*w/(-2*p.view.z),2,48);
 float blocked=0;
 float2 dir=float2(.8660254,.5);
 [unroll] for(int i=0;i<12;++i){
  int2 xy=int2(floor(p.pos.xy+radius*dir*(.2+.8*(i/11.0))));
  dir=float2(-.737369*dir.x-.67549*dir.y,.67549*dir.x-.737369*dir.y);
  float d=cameraDepth.Load(int3(clamp(xy,int2(0,0),int2(w,h)-1),0));
  float z=.05/max(.00001,1-d);
  float2 clip=((float2(xy)+.5)/size*2-1)*float2(1,-1);
  float3 delta=float3((clip-lens.zw)*z/lens.xy,-z)-p.view;
  float len=max(length(delta),.0001);
  blocked+=saturate((dot(N,delta)-.0015)/len)*saturate(1-len/.17);
 }
 return 1-min(.72,blocked*.16);
}
float3 fetchRGB(uint base,uint2 size,int2 xy,bool srgb){
 uint2 at=uint2(xy+int2(size))%size;
 uint pixel=texels.Load(base+4*(at.x+at.y*size.x));
 float3 c=float3(pixel&255,(pixel>>8)&255,(pixel>>16)&255)/255.;
 if(!srgb)return c;
 return lerp(c/12.92,pow((c+.055)/1.055,2.4),step(.04045,c));
}
// Repeat addressing. Blend in linear space, including across mip levels.
float3 mapLevel(uint header,uint2 size,uint level,float2 uv,bool srgb){
 uint base=texels.Load(header+12+8*level+(srgb?4:0));
 size=max(uint2(1,1),size>>level);
 float2 f=frac(uv)*size-.5;
 int2 xy=int2(floor(f)); f=frac(f);
 return lerp(lerp(fetchRGB(base,size,xy,srgb),fetchRGB(base,size,xy+int2(1,0),srgb),f.x),
             lerp(fetchRGB(base,size,xy+int2(0,1),srgb),fetchRGB(base,size,xy+1,srgb),f.x),f.y);
}
float3 sampleMap(uint id,float2 uv,float2 du,float2 dv,bool srgb){
 uint header=texels.Load(id*4);
 uint3 info=texels.Load3(header);
 du*=info.xy;dv*=info.xy;
 float lod=min(float(info.z),.5*log2(max(1.,max(dot(du,du),dot(dv,dv)))));
 uint level=uint(lod);
 float3 a=mapLevel(header,info.xy,level,uv,srgb);
 [branch] if(lod>level){
  float3 b=mapLevel(header,info.xy,min(level+1,info.z),uv,srgb);
  return lerp(a,b,lod-level);
 }
 return a;
}
float visibility(float3 pos,float nl,bool skinHere){
 if(shadows==0)return 1;
 uint w,h;depths.GetDimensions(w,h);
 float2 pixel=(pos.xy*float2(.5,-.5)+.5)*float2(w,h);
 // Fit the receiver plane in shadow texel coordinates. Each comparison
 // needs the depth at its own texel center, especially on curved models.
 float3 pointLS=float3(pixel,pos.z);
 float3 plane=cross(ddx(pointLS),ddy(pointLS));
 float2 slope=abs(plane.z)>1e-7?-plane.xy/plane.z:float2(0,0);
 int2 at=int2(floor(pixel));
 float bias=.0006+.0008*(1-nl);
 // A hard comparison on back-facing skin cuts through the wrapped
 // diffuse lobe along individual triangle edges. Approximate attenuation
 // through a thin layer using the separation along the light ray. Fade
 // the receiver gradient before the projected plane becomes singular.
 float grazing=1-smoothstep(0,.35,nl);
 float thickness=lerp(.009,.085,grazing);
 if(skinHere)slope*=1-grazing;
 float sum=0,weight=0;
 [unroll] for(int y=-1;y<=1;++y)[unroll] for(int x=-1;x<=1;++x){
  int2 sampleAt=clamp(at+int2(x,y),int2(0,0),int2(w,h)-1);
  float2 delta=float2(sampleAt)+.5-pixel;
  float z=pos.z+clamp(dot(delta,slope),-.03,.03)-bias;
  float2 tent=max(0,1.5-abs(delta));
  float tap=tent.x*tent.y;
  weight+=tap;
  float gap=z-depths.Load(int3(sampleAt,0));
  float lit=skinHere?1-smoothstep(0,thickness,gap):step(gap,0);
  sum+=tap*lit;
 }
 return weight>0?saturate(sum/weight):1;
}
float3 pitch(float3 p){
 return float3(p.x,rotation.z*p.y-rotation.w*p.z,rotation.w*p.y+rotation.z*p.z);
}
float3 orbit(float3 p){
 return float3(rotation.x*p.x+rotation.y*p.z,p.y,rotation.x*p.z-rotation.y*p.x);
}
float3 lightSpace(float3 q){
 return float3((q.xz-q.y*float2(frame.z,.48))/1.35,.5-.8*q.y);
}
float4 projectView(float3 v){
 float w=-v.z;
 return float4(v.xy*lens.xy+lens.zw*w,w-.05,w);
}
// Position-only passes do not fetch UVs, normals or material attributes.
float4 depthVS(float3 pos:POSITION):SV_POSITION{
 float3 q=orbit(pos);
 if(frame.w==2)return float4(lightSpace(q),1);
 return projectView(pitch(q)-float3(0,0,frame.x));
}
float4 floorVS(float3 pos:POSITION):SV_POSITION{
 float3 q=orbit(pos);
 q-=(q.y-frame.y)*float3(frame.z,1,.48);
 float4 clip=projectView(pitch(q)-float3(0,0,frame.x));
 clip.z=clip.w*.9999;
 return clip;
}
float4 floorPS():SV_TARGET{return float4(.012,.019,.039,.64);}
P vs(InputVertex v){
 float3 q=orbit(v.pos);
 P o;o.view=pitch(q)-float3(0,0,frame.x);
 o.pos=projectView(o.view);
 o.lightPos=lightSpace(q);o.uv=v.uv;o.maps=v.maps;o.scale=v.scale;
 o.normal=pitch(orbit(v.normal));
 o.packedMaps=v.packedMaps;o.strength=v.strength;o.materialId=v.materialId;
 o.rgb=v.rgb;o.mr=v.mr;
 return o;
}
// Trace a short segment towards the key in view space. Reject unrelated
// foreground layers and fade hits as the ray leaves the screen.
float contactVisibility(float3 v,float3 light){
 uint w,h;cameraDepth.GetDimensions(w,h);
 float2 size=float2(w,h);
 float occ=0;
 [unroll] for(int i=1;i<=10;++i){
  float t=i*.009;
  float3 q=v+t*light;
  float2 uv=(q.xy*lens.xy/max(.05,-q.z)+lens.zw)*float2(.5,-.5)+.5;
  float2 edge=min(uv,1-uv)*size;
  float d=cameraDepth.Load(int3(clamp(int2(uv*size),0,int2(w,h)-1),0));
  float gap=-q.z-.05/max(.00001,1-d);
  float hit=smoothstep(.002,.007,gap)*(1-smoothstep(.024,.05,gap));
  occ=max(occ,hit*saturate(min(edge.x,edge.y)*.2)*(1-smoothstep(.045,.09,t)));
 }
 return 1-.72*occ;
}
float3 encodeColor(float3 c){
 c=max(c,0)*exp2(exposure);
 return pow(saturate(c/(1+c)),1/2.2);
}
float4 shade(P p,out float4 transport){
 transport=0;
 float3 dx=ddx(p.view),dy=ddy(p.view);
 float2 du=ddx(p.uv),dv=ddy(p.uv);
 float3 N=normalize(cross(dx,dy));
 float3 V=normalize(-p.view);
 if(dot(N,V)<0)N=-N;
 float ao=accessibility(p,N);
 if(dot(p.normal,p.normal)>.00001){
  N=normalize(p.normal);
  if(dot(N,V)<0)N=-N;
 }
 // Reconstruct the tangent basis from position and UV derivatives, including mirrored UVs.
 float det=du.x*dv.y-du.y*dv.x;
 if(p.maps.y!=0&&abs(det)>1e-12){
  float3 tangent=(dx*dv.y-dy*du.y)*sign(det);
  float3 T=tangent-N*dot(tangent,N);
  T*=rsqrt(max(dot(T,T),1e-24));
  float3 B=cross(N,T);
  if(dot(B,(dy*du.x-dx*dv.x)*sign(det))<0)B=-B;
  float3 localN=sampleMap(p.maps.y,p.uv,du,dv,false)*2-1;
  localN.xy*=p.scale;
  if(dot(localN,localN)>.00001)N=normalize(T*localN.x+B*localN.y+N*localN.z);
 }
 float3 L=normalize(pitch(float3(frame.z,1,.48)));
 float3 H=normalize(L+V);
 float nl=saturate(dot(N,L)),nv=saturate(dot(N,V));
 // glTF metallic-roughness and occlusion are linear data, even when
 // packed into the same source image as another material channel.
 float3 orm=float3(1,1,1);
 if(p.packedMaps.x!=0)orm=sampleMap(p.packedMaps.x,p.uv,du,dv,false);
 if(p.packedMaps.y!=0&&aoEnabled>0){
  float baked=p.packedMaps.x==p.packedMaps.y?orm.r:sampleMap(p.packedMaps.y,p.uv,du,dv,false).r;
  ao*=lerp(1,baked,p.strength);
 }
 float rough=metalOverride>0?.23:clamp(p.mr.y*orm.g,.08,1);
 float metal=metalOverride>0?1:saturate(p.mr.x*orm.b);
 float3 base=metalOverride>0?float3(.63,.72,.84):p.rgb;
 if(metalOverride==0&&p.maps.x!=0)base*=sampleMap(p.maps.x,p.uv,du,dv,true);
 bool skinHere=skin>0&&(skinMaterial==0||p.materialId==skinMaterial);
 if(skinHere){
  metal=0;rough=.48;
  // Keep authored albedo detail under the skin preview tint.
  base=lerp(base,float3(.69,.30,.18)*(.4+dot(base,float3(.21,.72,.07))),.68);
 }
 float3 f0=lerp(float3(.04,.04,.04),base,metal);
 float3 F=f0+(1-f0)*pow(1-saturate(dot(H,V)),5);
 float a2=pow(rough,4);
 float nh=saturate(dot(N,H)),d=nh*nh*(a2-1)+1;
 float k=(rough+1)*(rough+1)/8;
 float spec=a2/max(.00001,12.56637*d*d*lerp(nl,1,k)*lerp(nv,1,k));
 float3 direct=nl*float3(1.45,1.32,1.18);
 float3 glossy=F*spec*direct;
 float3 diffuse=(1-F)*(1-metal)*base*.64*direct;
 float visible=visibility(p.lightPos,nl,skinHere);
 [branch] if(contacts>0&&shadows>0&&visible>0)visible*=contactVisibility(p.view,L);
 diffuse*=visible;
 glossy*=visible;
 if(skinHere){
  // Approximate shallow scattering with wider red than blue diffuse lobes
  // and a warm grazing response. No thickness data is required.
  float3 wrap=float3(.48,.24,.15);
  float3 soft=saturate((dot(N,L)+wrap)/(1+wrap));
  float back=saturate(-dot(N,L))*(1-nv);
  diffuse+=base*((soft-nl)*.78*visible+soft*(1-visible)*.13+
             back*float3(.42,.08,.025));
 }
 float sky=saturate(.5+.5*N.y);
 float3 ambient=base*(.14+.21*sky)*(1-.65*metal);
 float3 reflected=reflect(-V,N);
 // Analytic studio environment with a warm floor, cool sky and two softboxes.
 float spread=rough*rough;
 float horizon=smoothstep(-.08-spread,.08+spread,reflected.y);
 float3 env=lerp(float3(.16,.105,.08),float3(.25,.39,.60),horizon);
 float3 R=abs(reflected);
 float side=smoothstep(.78-.3*spread,.86+.1*spread,R.x)*(1-smoothstep(.38,.48+.4*spread,R.y));
 float top=smoothstep(.74-.4*spread,.86,reflected.y);
 env+=(side*float3(3.2,3.6,4.2)+top*float3(4.4,4,3.4))*(1-spread);
 [branch] if(panoramaEnabled>0){
  env=hdr(orientEnvironment(reflected),rough*6.5);
  ambient=base*diffuseLight(orientEnvironment(N))*.46*(1-.78*metal);
 }
 float3 fresnel=f0+(max(1-rough,f0)-f0)*pow(1-nv,5);
 float3 studio=env*fresnel*(1-.48*spread);
 float rim=saturate(dot(N,normalize(float3(.65,.45,-.62))));
 diffuse+=ao*ambient;
 glossy+=lerp(1,ao,rough)*studio+rim*rim*float3(.21,.37,.58);
 if(skinHere&&scatterLength>0){
  // Preserve the specular response separately. Only diffuse energy travels.
  transport=float4(min(diffuse,65000),1+float(p.materialId));
  return float4(encodeColor(glossy),1);
 }
 return float4(encodeColor(glossy+diffuse),1);
}
float4 ps(P p):SV_TARGET{
 float4 unused;
 return shade(p,unused);
}
struct SkinTargets { float4 surface:SV_TARGET0; float4 irradiance:SV_TARGET1; };
SkinTargets skinPS(P p){
 SkinTargets targets;
 targets.surface=shade(p,targets.irradiance);
 return targets;
}

// An exact 2x2 resolve in Qt's premultiplied output representation. This
// preserves partial coverage over the editor background and ground shadow.
Texture2D<float4> sourceColor:register(t4);
float4 resolveVS(uint id:SV_VertexID):SV_POSITION{
 float2 uv=float2((id<<1)&2,id&2);
 return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
float4 resolvePS(float4 pos:SV_POSITION):SV_TARGET{
 int2 start=int2(pos.xy)*2;
 float4 sum=0;
 [unroll] for(int y=0;y<2;++y)[unroll] for(int x=0;x<2;++x){
  float4 c=sourceColor.Load(int3(start+int2(x,y),0));
  sum+=float4(c.rgb*c.a,c.a);
 }
 return sum*.25;
}
)hlsl"
#include "model_optics.hlsl.inc"
 ;

 bool compile(){
  auto* d=device_.device();
  D3D12_ROOT_PARAMETER params[6]{};
  params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  params[0].Constants={0,0,25};
  params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
  params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,2,1,0,0};
  params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[2].DescriptorTable={1,&range};
  params[2].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_SIGNATURE_DESC signature{};
  signature.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
  params[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
  params[3].Descriptor.ShaderRegister=3;
  params[3].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_DESCRIPTOR_RANGE source{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,4,0,0};
  params[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[4].DescriptorTable={1,&source};
  params[4].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_DESCRIPTOR_RANGE scattering{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,5,0,0};
  params[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[5].DescriptorTable={1,&scattering};
  params[5].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  signature.NumParameters=6;signature.pParameters=params;
  Ptr<ID3DBlob> blob,vs,ps;
  if(FAILED(D3D12SerializeRootSignature(&signature,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr))||
     FAILED(d->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root_))))return false;
  auto build=[](const char* entry,const char* profile,ID3DBlob** code){
   Ptr<ID3DBlob> errors;
   auto hr=D3DCompile(shader,sizeof(shader)-1,"model",nullptr,nullptr,entry,profile,0,0,code,&errors);
   if(FAILED(hr)&&errors){
    OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
    std::fwrite(errors->GetBufferPointer(),1,errors->GetBufferSize(),stderr);
   }
   return SUCCEEDED(hr);
  };
  if(!build("vs","vs_5_0",&vs)||!build("ps","ps_5_0",&ps))return false;
  // Keep attribute locations tied to CPU storage even when Surface grows.
  constexpr UINT mat=offsetof(Vertex,surface);
  D3D12_INPUT_ELEMENT_DESC inputs[]={
   {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,offsetof(Vertex,x),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,mat+offsetof(Surface,r),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,mat+offsetof(Surface,metal),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",1,DXGI_FORMAT_R32G32_UINT,0,mat+offsetof(Surface,colorMap),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",2,DXGI_FORMAT_R32_FLOAT,0,mat+offsetof(Surface,normalScale),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",4,DXGI_FORMAT_R32G32_UINT,0,mat+offsetof(Surface,mrMap),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",5,DXGI_FORMAT_R32_FLOAT,0,mat+offsetof(Surface,aoStrength),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",6,DXGI_FORMAT_R32_UINT,0,mat+offsetof(Surface,material),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",3,DXGI_FORMAT_R32G32_FLOAT,0,offsetof(Vertex,u),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,offsetof(Vertex,nx),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
  D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
  p.pRootSignature=root_.Get();p.InputLayout={inputs,UINT(std::size(inputs))};
  p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
  p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;
  p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
  p.RasterizerState.DepthClipEnable=TRUE;
  p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
  p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
  p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
  p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  p.NumRenderTargets=1;p.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
  const auto hr=d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline_));
  if(FAILED(hr)){std::fprintf(stderr,"Model pipeline failed: %08lx\n",static_cast<unsigned long>(hr));return false;}
  Ptr<ID3DBlob> skinPS;
  if(!build("skinPS","ps_5_0",&skinPS))return false;
  auto skin=p;
  skin.NumRenderTargets=2;skin.RTVFormats[1]=DXGI_FORMAT_R16G16B16A16_FLOAT;
  skin.PS={skinPS->GetBufferPointer(),skinPS->GetBufferSize()};
  if(FAILED(d->CreateGraphicsPipelineState(&skin,IID_PPV_ARGS(&skinPipeline_))))return false;
  Ptr<ID3DBlob> depthVS,floorVS,floorPS;
  if(!build("depthVS","vs_5_0",&depthVS)||!build("floorVS","vs_5_0",&floorVS)||
     !build("floorPS","ps_5_0",&floorPS))return false;
  p.InputLayout={inputs,1};
  p.VS={floorVS->GetBufferPointer(),floorVS->GetBufferSize()};
  p.PS={floorPS->GetBufferPointer(),floorPS->GetBufferSize()};
  if(FAILED(d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&floorPipeline_))))return false;
  Ptr<ID3DBlob> groundVS,groundPS;
  if(!build("groundVS","vs_5_0",&groundVS)||!build("groundPS","ps_5_0",&groundPS))return false;
  auto ground=p;ground.InputLayout={};
  ground.VS={groundVS->GetBufferPointer(),groundVS->GetBufferSize()};
  ground.PS={groundPS->GetBufferPointer(),groundPS->GetBufferSize()};
  ground.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
  if(FAILED(d->CreateGraphicsPipelineState(&ground,IID_PPV_ARGS(&groundPipeline_))))return false;
  Ptr<ID3DBlob> resolveVS,resolvePS;
  if(!build("resolveVS","vs_5_0",&resolveVS)||!build("resolvePS","ps_5_0",&resolvePS))return false;
  auto resolve=p;
  resolve.InputLayout={};resolve.DSVFormat=DXGI_FORMAT_UNKNOWN;
  resolve.DepthStencilState.DepthEnable=FALSE;
  resolve.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
  resolve.VS={resolveVS->GetBufferPointer(),resolveVS->GetBufferSize()};
  resolve.PS={resolvePS->GetBufferPointer(),resolvePS->GetBufferSize()};
  if(FAILED(d->CreateGraphicsPipelineState(&resolve,IID_PPV_ARGS(&resolvePipeline_))))return false;
  auto post=[&](const char* name,Ptr<ID3D12PipelineState>& pipeline){
   Ptr<ID3DBlob> code;
   if(!build(name,"ps_5_0",&code))return false;
   resolve.PS={code->GetBufferPointer(),code->GetBufferSize()};
   return SUCCEEDED(d->CreateGraphicsPipelineState(&resolve,IID_PPV_ARGS(&pipeline)));
  };
  if(!post("diffusionPS",diffusionPipeline_)||!post("lensPS",lensPipeline_))return false;
  p.VS={depthVS->GetBufferPointer(),depthVS->GetBufferSize()};
  p.PS={};p.NumRenderTargets=0;p.RTVFormats[0]=DXGI_FORMAT_UNKNOWN;
  return SUCCEEDED(d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&shadowPipeline_)));
 }
 bool createShadow(){
  auto* d=device_.device();
  D3D12_DESCRIPTOR_HEAP_DESC h{};h.NumDescriptors=1;h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
  if(FAILED(d->CreateDescriptorHeap(&h,IID_PPV_ARGS(&shadowDepth_))))return false;
  if(FAILED(d->CreateDescriptorHeap(&h,IID_PPV_ARGS(&cameraDSV_))))return false;
  h.NumDescriptors=5;
  h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;h.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
  if(FAILED(d->CreateDescriptorHeap(&h,IID_PPV_ARGS(&shadowView_))))return false;
  D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  desc.Width=desc.Height=shadowSize;desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
  desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
  if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
     nullptr,IID_PPV_ARGS(&shadow_))))return false;
  D3D12_DEPTH_STENCIL_VIEW_DESC ds{};ds.Format=DXGI_FORMAT_D32_FLOAT;ds.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
  d->CreateDepthStencilView(shadow_.Get(),&ds,shadowDepth_->GetCPUDescriptorHandleForHeapStart());
  D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
  srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;srv.Texture2D.MipLevels=1;
  d->CreateShaderResourceView(shadow_.Get(),&srv,shadowView_->GetCPUDescriptorHandleForHeapStart());
  return true;
 }
 bool buffer(UINT64 bytes,bool upload,Ptr<ID3D12Resource>& result){
  D3D12_HEAP_PROPERTIES heap{};heap.Type=upload?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
  desc.Width=bytes;desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
  desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  return SUCCEEDED(device_.device()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
   upload?D3D12_RESOURCE_STATE_GENERIC_READ:D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(result.ReleaseAndGetAddressOf())));
 }
 // RTV slots: scene, resolved, scratch, skin diffuse.
 // SRV slots: shadow, camera, scene, scratch, skin diffuse.
 D3D12_CPU_DESCRIPTOR_HANDLE targetView(UINT index)const{
  auto handle=rtv_->GetCPUDescriptorHandleForHeapStart();
  handle.ptr+=index*device_.device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  return handle;
 }
 D3D12_GPU_DESCRIPTOR_HANDLE shaderView(UINT index)const{
  auto handle=shadowView_->GetGPUDescriptorHandleForHeapStart();
  handle.ptr+=index*device_.device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  return handle;
 }
 void sampled(ID3D12Resource* resource,UINT index){
  auto handle=shadowView_->GetCPUDescriptorHandleForHeapStart();
  handle.ptr+=index*device_.device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  device_.device()->CreateShaderResourceView(resource,nullptr,handle);
 }
 bool postTargets(const Camera& c){
  if(!c.diffuseSkin()&&!c.dof)return true;
  auto allocate=[&](Ptr<ID3D12Resource>& resource,UINT slot,DXGI_FORMAT format){
   if(resource)return true;
   auto desc=color_->GetDesc();desc.Format=format;
   D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
   if(FAILED(device_.device()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
       D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&resource))))return false;
   device_.device()->CreateRenderTargetView(resource.Get(),nullptr,targetView(slot));
   sampled(resource.Get(),slot+1);
   return true;
  };
  return allocate(scratch_,2,DXGI_FORMAT_R8G8B8A8_UNORM)&&
         (!c.diffuseSkin()||allocate(transport_,3,DXGI_FORMAT_R16G16B16A16_FLOAT));
 }
 bool targets(UINT w,UINT h,bool halfSize){
  if(w==w_&&h==h_&&halfSize==(resolved_.Get()!=nullptr))return true;
  w_=h_=0;cache_.resize();
  auto* d=device_.device();
  D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  desc.Width=w;desc.Height=h;desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
  desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
  if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_RENDER_TARGET,
    nullptr,IID_PPV_ARGS(color_.ReleaseAndGetAddressOf()))))return false;
  resolved_.Reset();scratch_.Reset();transport_.Reset();sampled(color_.Get(),2);
  auto output=desc;
  if(halfSize){
   output.Width/=2;output.Height/=2;
   if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&output,D3D12_RESOURCE_STATE_RENDER_TARGET,
       nullptr,IID_PPV_ARGS(&resolved_))))return false;
   resolvedRTV_=targetView(1);
   d->CreateRenderTargetView(resolved_.Get(),nullptr,resolvedRTV_);
  }
  d->GetCopyableFootprints(&output,0,1,0,&layout_,nullptr,nullptr,&readbackBytes_);
  if(!buffer(readbackBytes_,false,readback_))return false;
  desc.Format=DXGI_FORMAT_D32_FLOAT;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
  if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_DEPTH_WRITE,
    nullptr,IID_PPV_ARGS(depth_.ReleaseAndGetAddressOf()))))return false;
  d->CreateRenderTargetView(color_.Get(),nullptr,rtv_->GetCPUDescriptorHandleForHeapStart());
  d->CreateDepthStencilView(depth_.Get(),nullptr,dsv_->GetCPUDescriptorHandleForHeapStart());
  desc.Format=DXGI_FORMAT_R32_TYPELESS;
  if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
     nullptr,IID_PPV_ARGS(cameraDepth_.ReleaseAndGetAddressOf()))))return false;
  D3D12_DEPTH_STENCIL_VIEW_DESC ds{};ds.Format=DXGI_FORMAT_D32_FLOAT;ds.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
  d->CreateDepthStencilView(cameraDepth_.Get(),&ds,cameraDSV_->GetCPUDescriptorHandleForHeapStart());
  D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
  srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;srv.Texture2D.MipLevels=1;
  auto handle=shadowView_->GetCPUDescriptorHandleForHeapStart();
  handle.ptr+=d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  d->CreateShaderResourceView(cameraDepth_.Get(),&srv,handle);
  w_=w;h_=h;return true;
 }
public:
 bool start(bool warp=false){
  if(device_.active()||!(warp?device_.start_warp():device_.start()))return false;
  auto* d=device_.device();
  D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.NumDescriptors=4;heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
  if(FAILED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtv_))))return false;
  heap.NumDescriptors=1;heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
  return SUCCEEDED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&dsv_)))&&compile()&&createShadow()&&fence_.start(device_)&&
   SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator_)))&&
   SUCCEEDED(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),pipeline_.Get(),IID_PPV_ARGS(&list_)))&&
   SUCCEEDED(list_->Close());
 }
 bool adapterInfo(DXGI_ADAPTER_DESC1& info)const{
  Ptr<IDXGIFactory4> factory;
  Ptr<IDXGIAdapter1> adapter;
  return device_.active()&&SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))&&
    SUCCEEDED(factory->EnumAdapterByLuid(device_.device()->GetAdapterLuid(),IID_PPV_ARGS(&adapter)))&&
    SUCCEEDED(adapter->GetDesc1(&info));
 }
 bool environment(const Environment* map){
  if(failed_||!list_)return false;
  if(!map){panorama_.Reset();environmentPending_=false;return true;}
  if(!map->valid())return false;
  Ptr<ID3D12Resource> next;
  const auto bytes=map->rgb.size()*sizeof(float);
  if(!buffer(bytes+sizeof(map->diffuse),true,next))return false;
  void* data=nullptr;D3D12_RANGE none{0,0};
  if(FAILED(next->Map(0,&none,&data)))return false;
  std::memcpy(data,map->rgb.data(),bytes);
  std::memcpy(static_cast<unsigned char*>(data)+bytes,map->diffuse.data(),sizeof(map->diffuse));
  next->Unmap(0,nullptr);
  environmentPending_=true;panorama_=std::move(next);return true;
 }
 bool upload(const std::vector<Vertex>& mesh,const std::vector<Texture>& textures={},
             const std::vector<unsigned>& indices={}){
  if(failed_||!list_||mesh.empty()||mesh.size()>maxPreviewVertices)return false;
  if(indices.empty()&&mesh.size()%3)return false;
  if(indices.size()%3||indices.size()/3>maxPreviewTriangles)return false;
  for(unsigned index:indices)if(index>=mesh.size())return false;
  for(const auto& v:mesh)
   if(!std::isfinite(v.surface.aoStrength)||v.surface.aoStrength<0||v.surface.aoStrength>1||
      !std::isfinite(v.nx)||!std::isfinite(v.ny)||!std::isfinite(v.nz)||
      !std::isfinite(v.u)||!std::isfinite(v.v)||!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
  std::vector<unsigned> packed;
  if(!pack_textures(mesh,textures,packed))return false;
  Ptr<ID3D12Resource> images;
  if(!buffer(packed.size()*4,true,images))return false;
  const UINT bytes=UINT(mesh.size()*sizeof(Vertex));
  Ptr<ID3D12Resource> next;
  const UINT indexBytes=UINT(indices.size()*sizeof(unsigned));
  if(!buffer(bytes+indexBytes,true,next))return false;
  void* data=nullptr;D3D12_RANGE none{0,0};
  if(FAILED(images->Map(0,&none,&data)))return false;
  std::memcpy(data,packed.data(),packed.size()*4);images->Unmap(0,nullptr);
  if(FAILED(next->Map(0,&none,&data)))return false;
  std::memcpy(data,mesh.data(),bytes);
  if(indexBytes)std::memcpy(static_cast<unsigned char*>(data)+bytes,indices.data(),indexBytes);
  next->Unmap(0,nullptr);
  meshPending_=true;cache_.invalidate();
  indexCount_=UINT(indices.size());
  maps_=std::move(images);vertices_=std::move(next);count_=UINT(mesh.size());return true;
 }
 DepthPasses depthPasses()const{return passes_;}
 void invalidateDepth(){cache_.invalidate();}
 unsigned stagedCopies()const{return copies_;}
 FrameTimes timings()const{return times_;}
 UINT64 readbackBytes()const{return readbackBytes_;}
 // w/h specify internal size. With resolve2x, emit half-width, half-height
 // premultiplied RGBA. The default keeps the straight-alpha API.
 bool render(UINT w,UINT h,const Camera& c,unsigned char* rgba,size_t stride,bool resolve2x=false){
  times_={};passes_={};copies_=0;
  if(resolve2x&&((w|h)&1))return false;
  if(!std::isfinite(c.focusOffset)||!std::isfinite(c.scattering)||!std::isfinite(c.fStop)||
     !std::isfinite(c.distance)||c.fStop<=0||c.scattering<0)return false;
  const UINT outW=resolve2x?w/2:w,outH=resolve2x?h/2:h;
  if(!count_||failed_||!rgba||!w||!h||w>4096||h>4096||stride<size_t(outW)*4||
     !device_.active()||!targets(w,h,resolve2x)||!postTargets(c))return false;
  if(FAILED(allocator_->Reset())||FAILED(list_->Reset(allocator_.Get(),pipeline_.Get())))return false;
  const bool timing=c.profile&&startTiming();
  auto stamp=[&](UINT i){if(timing)list_->EndQuery(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,i);};
  stamp(0);
  if(meshPending_){
   stage(vertices_,vertexUpload_,D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER|D3D12_RESOURCE_STATE_INDEX_BUFFER);
   stage(maps_,mapUpload_,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   meshPending_=false;
  }
  if(environmentPending_){
   stage(panorama_,environmentUpload_,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   environmentPending_=false;
  }
  auto rt=rtv_->GetCPUDescriptorHandleForHeapStart(),ds=dsv_->GetCPUDescriptorHandleForHeapStart();
  const float clear[4]={};
  list_->ClearRenderTargetView(rt,clear,0,nullptr);
  list_->ClearDepthStencilView(ds,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
  list_->OMSetRenderTargets(1,&rt,FALSE,&ds);
  D3D12_VIEWPORT vp{0,0,float(w),float(h),0,1};D3D12_RECT rect{0,0,LONG(w),LONG(h)};
  list_->RSSetViewports(1,&vp);list_->RSSetScissorRects(1,&rect);
  list_->SetGraphicsRootSignature(root_.Get());
  const D3D12_VERTEX_BUFFER_VIEW vb{vertices_->GetGPUVirtualAddress(),UINT(count_*sizeof(Vertex)),sizeof(Vertex)};
  list_->IASetVertexBuffers(0,1,&vb);list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  if(indexCount_){
   const D3D12_INDEX_BUFFER_VIEW ib{vb.BufferLocation+vb.SizeInBytes,UINT(indexCount_*sizeof(UINT)),DXGI_FORMAT_R32_UINT};
   list_->IASetIndexBuffer(&ib);
  }
  // Geometry and draw order must match across all depth, color and shadow passes.
  const auto draw=[&]{
   if(indexCount_)list_->DrawIndexedInstanced(indexCount_,1,0,0,0);
   else list_->DrawInstanced(count_,1,0,0);
  };
  const float yaw=c.yaw*.01745329252f,pitch=c.pitch*.01745329252f,f=1.8f*std::min(w,h);
  float params[]={std::cos(yaw),std::sin(yaw),std::cos(pitch),std::sin(pitch),
   f/w,f/h,2*c.panX/w,-2*c.panY/h,c.distance,c.floor,c.keyX,0,c.metal?1.f:0.f,c.shadow?1.f:0.f,
   c.ao?1.f:0.f,c.skin?1.f:0.f,panorama_?1.f:0.f,std::clamp(c.exposure,-5.f,5.f),
   std::cos(c.environmentYaw*.01745329252f),std::sin(c.environmentYaw*.01745329252f)};
  static_assert(sizeof(params)==20*sizeof(float));
  list_->SetGraphicsRoot32BitConstant(0,c.skinMaterial,20);
  const float focus=std::max(.1f,c.distance+std::clamp(c.focusOffset,-.8f,.8f));
  // 0.9 * 36 mm focal length in the normalized 500 mm scene.
  constexpr float focal=.0648f;
  const float optics[]={c.contact?1.f:0.f,c.diffuseSkin()?std::clamp(c.scattering,.0002f,.024f):0.f,
                        focus,.5f*focal/std::clamp(c.fStop,.7f,16.f)*focus/(focus-focal)};
  list_->SetGraphicsRoot32BitConstants(0,4,optics,21);
  auto depthPass=[&](ID3D12Resource* target,D3D12_CPU_DESCRIPTOR_HANDLE dsv,UINT width,UINT height,float pass){
   D3D12_RESOURCE_BARRIER transition{};transition.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   transition.Transition={target,0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_DEPTH_WRITE};
   list_->ResourceBarrier(1,&transition);
   list_->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
   list_->OMSetRenderTargets(0,nullptr,FALSE,&dsv);
   D3D12_VIEWPORT sv{0,0,float(width),float(height),0,1};
   D3D12_RECT sr{0,0,LONG(width),LONG(height)};
   list_->RSSetViewports(1,&sv);list_->RSSetScissorRects(1,&sr);
   list_->SetPipelineState(shadowPipeline_.Get());
   params[11]=pass;
   list_->SetGraphicsRoot32BitConstants(0,20,params,0);
   draw();
   list_->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
   std::swap(transition.Transition.StateBefore,transition.Transition.StateAfter);
   list_->ResourceBarrier(1,&transition);
  };
  const auto required=cache_.required(c);
  if(required.shadow)depthPass(shadow_.Get(),shadowDepth_->GetCPUDescriptorHandleForHeapStart(),shadowSize,shadowSize,2);
  if(required.camera)depthPass(cameraDepth_.Get(),cameraDSV_->GetCPUDescriptorHandleForHeapStart(),w,h,0);
  stamp(1);
  params[11]=0;
  list_->OMSetRenderTargets(1,&rt,FALSE,&ds);
  list_->RSSetViewports(1,&vp);list_->RSSetScissorRects(1,&rect);
  if(c.diffuseSkin()){
   const D3D12_CPU_DESCRIPTOR_HANDLE views[]={rt,targetView(3)};
   list_->ClearRenderTargetView(views[1],clear,0,nullptr);
   list_->OMSetRenderTargets(2,views,FALSE,&ds);
  }
  list_->SetPipelineState(c.diffuseSkin()?skinPipeline_.Get():pipeline_.Get());
  ID3D12DescriptorHeap* heaps[]={shadowView_.Get()};
  list_->SetDescriptorHeaps(1,heaps);
  list_->SetGraphicsRootDescriptorTable(2,shadowView_->GetGPUDescriptorHandleForHeapStart());
  list_->SetGraphicsRootShaderResourceView(1,maps_->GetGPUVirtualAddress());
  list_->SetGraphicsRootShaderResourceView(3,panorama_?panorama_->GetGPUVirtualAddress():maps_->GetGPUVirtualAddress());
  list_->SetGraphicsRoot32BitConstants(0,20,params,0);
  draw();
  if(c.shadow){
   if(c.diffuseSkin())list_->OMSetRenderTargets(1,&rt,FALSE,&ds);
   if(c.contact){
    list_->SetPipelineState(groundPipeline_.Get());
    list_->DrawInstanced(3,1,0,0);
   }else{
    list_->SetPipelineState(floorPipeline_.Get());
    draw();
   }
  }
  auto* output=color_.Get();
  D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  // Each full-screen draw reads the previous surface and writes to a
  // different one. Restore RT states so the next frame can reuse either.
  auto post=[&](ID3D12PipelineState* pipeline,bool skinPass,bool halfSize){
   const bool scene=output==color_.Get();
   const auto dest=halfSize?resolvedRTV_:targetView(scene?2:0);
   list_->OMSetRenderTargets(1,&dest,FALSE,nullptr);
   D3D12_RESOURCE_BARRIER barriers[2]{};
   const UINT n=skinPass?2:1;
   for(UINT i=0;i<n;++i){
    barriers[i].Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barriers[i].Transition={i?transport_.Get():output,0,D3D12_RESOURCE_STATE_RENDER_TARGET,
                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
   }
   list_->ResourceBarrier(n,barriers);
   if(halfSize){
    D3D12_VIEWPORT resolveViewport{0,0,float(outW),float(outH),0,1};
    D3D12_RECT region{0,0,LONG(outW),LONG(outH)};
    list_->RSSetViewports(1,&resolveViewport);list_->RSSetScissorRects(1,&region);
   }
   list_->SetPipelineState(pipeline);
   list_->SetGraphicsRootDescriptorTable(4,shaderView(scene?2:3));
   if(skinPass)list_->SetGraphicsRootDescriptorTable(5,shaderView(4));
   list_->DrawInstanced(3,1,0,0);
   for(UINT i=0;i<n;++i)std::swap(barriers[i].Transition.StateBefore,barriers[i].Transition.StateAfter);
   list_->ResourceBarrier(n,barriers);
   output=halfSize?resolved_.Get():(scene?scratch_.Get():color_.Get());
  };
  if(c.diffuseSkin())post(diffusionPipeline_.Get(),true,false);
  if(c.dof)post(lensPipeline_.Get(),false,false);
  if(resolve2x)post(resolvePipeline_.Get(),false,true);
  stamp(2);
  barrier.Transition={output,0,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE};
  list_->ResourceBarrier(1,&barrier);
  D3D12_TEXTURE_COPY_LOCATION dst{},src{};
  dst.pResource=readback_.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=layout_;
  src.pResource=output;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  list_->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
  std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);list_->ResourceBarrier(1,&barrier);
  stamp(3);
  if(timing)list_->ResolveQueryData(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,4,ticks_.Get(),0);
  if(FAILED(list_->Close())){failed_=true;return false;}
  ID3D12CommandList* commands[]={list_.Get()};device_.queue()->ExecuteCommandLists(1,commands);
  if(!fence_.wait_idle(device_)){failed_=true;return false;}
  vertexUpload_.Reset();mapUpload_.Reset();environmentUpload_.Reset();
  cache_.complete(c,required);passes_=required;
  if(timing)readTiming();
  void* data=nullptr;
  if(FAILED(readback_->Map(0,nullptr,&data)))return false;
  for(UINT y=0;y<outH;++y)std::memcpy(rgba+y*stride,static_cast<unsigned char*>(data)+layout_.Offset+
    size_t(y)*layout_.Footprint.RowPitch,outW*4);
  D3D12_RANGE none{0,0};readback_->Unmap(0,&none);
  return true;
 }
};
}
