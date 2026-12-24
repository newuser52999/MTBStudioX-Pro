#pragma once
#include "dx12_fence.hpp"
#include "model_surface.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace mtb::model {
struct Camera {
 float yaw=30,pitch=15,distance=2.6f,panX=0,panY=0;
 float floor=-.5f,keyX=-.55f;
 bool metal=false,shadow=true;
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
 Ptr<ID3D12PipelineState> pipeline_,shadowPipeline_;
 Ptr<ID3D12DescriptorHeap> shadowView_,shadowDepth_;
 Ptr<ID3D12Resource> shadow_,maps_;
 static constexpr UINT shadowSize=1024;
 Ptr<ID3D12DescriptorHeap> rtv_,dsv_;
 Ptr<ID3D12Resource> color_,depth_,readback_,vertices_;
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout_{};
 UINT count_=0,w_=0,h_=0;
 bool failed_=false;
 static constexpr char shader[]=R"hlsl(
cbuffer Camera : register(b0) {
 float4 rotation; // cos/sin yaw, cos/sin pitch
 float4 lens;     // focal scale and pan in clip coordinates
 float4 frame;    // distance, ground height, light x, shadow pass
 float metalOverride,shadows;
};
struct InputVertex {float3 pos:POSITION; float3 rgb:COLOR; float2 mr:TEXCOORD; uint2 maps:TEXCOORD1; float scale:TEXCOORD2; float2 uv:TEXCOORD3;};
struct P {float4 pos:SV_POSITION; float3 view:TEXCOORD0; float3 rgb:COLOR; float2 mr:TEXCOORD1;
 float2 uv:TEXCOORD2; nointerpolation uint2 maps:TEXCOORD3;
 float scale:TEXCOORD4; float3 lightPos:TEXCOORD5;
};
ByteAddressBuffer texels:register(t0);
Texture2D<float> depths:register(t1);
float3 fetchRGB(uint base,uint2 size,int2 xy,bool srgb){
 uint2 at=uint2(xy+int2(size))%size;
 uint pixel=texels.Load(base+4*(at.x+at.y*size.x));
 float3 c=float3(pixel&255,(pixel>>8)&255,(pixel>>16)&255)/255.;
 if(!srgb)return c;
 return lerp(c/12.92,pow((c+.055)/1.055,2.4),step(.04045,c));
}
// Repeat addressing and bilinear filtering in linear space.
float3 sampleMap(uint id,float2 uv,bool srgb){
 uint base=texels.Load(id*4);
 uint2 size=texels.Load2(base);
 float2 f=frac(uv)*size-.5;
 int2 xy=int2(floor(f)); f=frac(f);
 return lerp(lerp(fetchRGB(base+8,size,xy,srgb),fetchRGB(base+8,size,xy+int2(1,0),srgb),f.x),
             lerp(fetchRGB(base+8,size,xy+int2(0,1),srgb),fetchRGB(base+8,size,xy+1,srgb),f.x),f.y);
}
float visibility(float3 pos,float nl){
 if(shadows==0)return 1;
 uint w,h;depths.GetDimensions(w,h);
 int2 at=int2((pos.xy*float2(.5,-.5)+.5)*float2(w,h));
 float z=pos.z-.0015-.004*(1-nl);
 float sum=0;
 [unroll] for(int y=-1;y<=1;++y)[unroll] for(int x=-1;x<=1;++x){
  int2 sampleAt=clamp(at+int2(x,y),int2(0,0),int2(w,h)-1);
  sum+=step(z,depths.Load(int3(sampleAt,0)));
 }
 return sum/9;
}
float3 pitch(float3 p){
 return float3(p.x,rotation.z*p.y-rotation.w*p.z,rotation.w*p.y+rotation.z*p.z);
}
P vs(InputVertex v){
 float3 q=float3(rotation.x*v.pos.x+rotation.y*v.pos.z,v.pos.y,
                 rotation.x*v.pos.z-rotation.y*v.pos.x);
 // Orthographic coordinates along the key ray. Higher y is closer to the light.
 float3 lp=float3((q.xz-q.y*float2(frame.z,.48))/1.35,.5-.8*q.y);
 // Project each triangle along the key light onto the model's support plane.
 if(frame.w>0)q-=(q.y-frame.y)*float3(frame.z,1,.48);
 P o;o.view=pitch(q)-float3(0,0,frame.x);
 float w=-o.view.z;
 o.pos=float4(o.view.xy*lens.xy+lens.zw*w,frame.w>0?w*.9999:w-.05,w);
 if(frame.w==2)o.pos=float4(lp,1);
 o.lightPos=lp;o.uv=v.uv;o.maps=v.maps;o.scale=v.scale;
 o.rgb=v.rgb;o.mr=v.mr;
 return o;
}
float4 ps(P p):SV_TARGET {
 if(frame.w>0)return float4(.012,.019,.039,.64);
 float3 dx=ddx(p.view),dy=ddy(p.view);
 float2 du=ddx(p.uv),dv=ddy(p.uv);
 float3 N=normalize(cross(dx,dy));
 float3 V=normalize(-p.view);
 if(dot(N,V)<0)N=-N;
 // Reconstruct the tangent basis from position and UV derivatives, including mirrored UVs.
 float det=du.x*dv.y-du.y*dv.x;
 if(p.maps.y!=0&&abs(det)>1e-12){
  float3 T=normalize((dx*dv.y-dy*du.y)*sign(det));
  float3 B=cross(N,T);
  if(dot(B,(dy*du.x-dx*dv.x)*sign(det))<0)B=-B;
  float3 localN=sampleMap(p.maps.y,p.uv,false)*2-1;
  localN.xy*=p.scale;
  if(dot(localN,localN)>.00001)N=normalize(T*localN.x+B*localN.y+N*localN.z);
 }
 float3 L=normalize(pitch(float3(frame.z,1,.48)));
 float3 H=normalize(L+V);
 float nl=saturate(dot(N,L)),nv=saturate(dot(N,V));
 float rough=metalOverride>0?.23:clamp(p.mr.y,.08,1);
 float metal=metalOverride>0?1:saturate(p.mr.x);
 float3 base=metalOverride>0?float3(.63,.72,.84):p.rgb;
 if(metalOverride==0&&p.maps.x!=0)base*=sampleMap(p.maps.x,p.uv,true);
 float3 f0=lerp(float3(.04,.04,.04),base,metal);
 float3 F=f0+(1-f0)*pow(1-saturate(dot(H,V)),5);
 float a2=pow(rough,4);
 float nh=saturate(dot(N,H)),d=nh*nh*(a2-1)+1;
 float k=(rough+1)*(rough+1)/8;
 float spec=a2/max(.00001,12.56637*d*d*lerp(nl,1,k)*lerp(nv,1,k));
 float3 key=((1-F)*(1-metal)*base*.64+F*spec)*nl*float3(1.45,1.32,1.18);
 key*=visibility(p.lightPos,nl);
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
 float3 fresnel=f0+(max(1-rough,f0)-f0)*pow(1-nv,5);
 float3 studio=env*fresnel*(1-.48*spread);
 float rim=saturate(dot(N,normalize(float3(.65,.45,-.62))));
 float3 c=key+ambient+studio+rim*rim*float3(.21,.37,.58);
 return float4(pow(saturate(c/(1+c)),1/2.2),1);
}
)hlsl";

 bool compile(){
  auto* d=device_.device();
  D3D12_ROOT_PARAMETER params[3]{};
  params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  params[0].Constants={0,0,14};
  params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
  params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,1,0,0};
  params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[2].DescriptorTable={1,&range};
  params[2].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_SIGNATURE_DESC signature{};
  signature.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
  signature.NumParameters=3;signature.pParameters=params;
  Ptr<ID3DBlob> blob,vs,ps;
  if(FAILED(D3D12SerializeRootSignature(&signature,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr))||
     FAILED(d->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root_))))return false;
  auto build=[](const char* entry,const char* profile,ID3DBlob** code){
   Ptr<ID3DBlob> errors;
   auto hr=D3DCompile(shader,sizeof(shader)-1,"model",nullptr,nullptr,entry,profile,0,0,code,&errors);
   if(FAILED(hr)&&errors)OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
   return SUCCEEDED(hr);
  };
  if(!build("vs","vs_5_0",&vs)||!build("ps","ps_5_0",&ps))return false;
  D3D12_INPUT_ELEMENT_DESC inputs[]={
   {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",1,DXGI_FORMAT_R32G32_UINT,0,32,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",2,DXGI_FORMAT_R32_FLOAT,0,40,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
   {"TEXCOORD",3,DXGI_FORMAT_R32G32_FLOAT,0,44,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
  D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
  p.pRootSignature=root_.Get();p.InputLayout={inputs,6};
  p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
  p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;
  p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
  p.RasterizerState.DepthClipEnable=TRUE;
  p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
  p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
  p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
  p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  p.NumRenderTargets=1;p.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
  if(FAILED(d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline_))))return false;
  p.PS={};p.NumRenderTargets=0;p.RTVFormats[0]=DXGI_FORMAT_UNKNOWN;
  return SUCCEEDED(d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&shadowPipeline_)));
 }
 bool createShadow(){
  auto* d=device_.device();
  D3D12_DESCRIPTOR_HEAP_DESC h{};h.NumDescriptors=1;h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
  if(FAILED(d->CreateDescriptorHeap(&h,IID_PPV_ARGS(&shadowDepth_))))return false;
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
 bool targets(UINT w,UINT h){
  if(w==w_&&h==h_)return true;
  w_=h_=0;
  auto* d=device_.device();
  D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  desc.Width=w;desc.Height=h;desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
  desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
  if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_RENDER_TARGET,
    nullptr,IID_PPV_ARGS(color_.ReleaseAndGetAddressOf()))))return false;
  UINT64 bytes=0;
  d->GetCopyableFootprints(&desc,0,1,0,&layout_,nullptr,nullptr,&bytes);
  if(!buffer(bytes,false,readback_))return false;
  desc.Format=DXGI_FORMAT_D32_FLOAT;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
  if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_DEPTH_WRITE,
    nullptr,IID_PPV_ARGS(depth_.ReleaseAndGetAddressOf()))))return false;
  d->CreateRenderTargetView(color_.Get(),nullptr,rtv_->GetCPUDescriptorHandleForHeapStart());
  d->CreateDepthStencilView(depth_.Get(),nullptr,dsv_->GetCPUDescriptorHandleForHeapStart());
  w_=w;h_=h;return true;
 }
public:
 bool start(bool warp=false){
  if(device_.active()||!(warp?device_.start_warp():device_.start()))return false;
  auto* d=device_.device();
  D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.NumDescriptors=1;heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
  if(FAILED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtv_))))return false;
  heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
  return SUCCEEDED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&dsv_)))&&compile()&&createShadow()&&fence_.start(device_)&&
   SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator_)))&&
   SUCCEEDED(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),pipeline_.Get(),IID_PPV_ARGS(&list_)))&&
   SUCCEEDED(list_->Close());
 }
 bool upload(const std::vector<Vertex>& mesh,const std::vector<Texture>& textures={}){
  if(failed_||!list_||mesh.empty()||mesh.size()%3||mesh.size()>360000)return false;
  if(textures.size()>64)return false;
  for(const auto& v:mesh)
   if(v.surface.colorMap>textures.size()||v.surface.normalMap>textures.size()||
      !std::isfinite(v.u)||!std::isfinite(v.v)||!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
  // Offset table, then width, height and tightly packed RGBA8 for each image.
  std::vector<UINT> packed(textures.size()+1);
  // Valid neutral entry even if the shader compiler flattens a branch.
  packed[0]=UINT(packed.size()*4);
  packed.insert(packed.end(),{1u,1u,0xffffffffu});
  size_t id=0,total=0;
  for(const auto& t:textures){
   if(!t.width||!t.height||t.width>8192||t.height>8192||
      t.rgba.size()!=size_t(t.width)*t.height*4||(total+=t.rgba.size())>64u*1024*1024)return false;
   packed[++id]=UINT(packed.size()*4);
   packed.push_back(t.width);packed.push_back(t.height);
   const auto start=packed.size();packed.resize(start+t.rgba.size()/4);
   std::memcpy(packed.data()+start,t.rgba.data(),t.rgba.size());
  }
  Ptr<ID3D12Resource> images;
  if(!buffer(packed.size()*4,true,images))return false;
  const UINT bytes=UINT(mesh.size()*sizeof(Vertex));
  Ptr<ID3D12Resource> next;
  if(!buffer(bytes,true,next))return false;
  void* data=nullptr;D3D12_RANGE none{0,0};
  if(FAILED(images->Map(0,&none,&data)))return false;
  std::memcpy(data,packed.data(),packed.size()*4);images->Unmap(0,nullptr);
  if(FAILED(next->Map(0,&none,&data)))return false;
  std::memcpy(data,mesh.data(),bytes);next->Unmap(0,nullptr);
  maps_=std::move(images);vertices_=std::move(next);count_=UINT(mesh.size());return true;
 }
 bool render(UINT w,UINT h,const Camera& c,unsigned char* rgba,size_t stride){
  if(!count_||failed_||!rgba||!w||!h||w>4096||h>4096||stride<size_t(w)*4||!device_.active()||!targets(w,h))return false;
  if(FAILED(allocator_->Reset())||FAILED(list_->Reset(allocator_.Get(),pipeline_.Get())))return false;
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
  const float yaw=c.yaw*.01745329252f,pitch=c.pitch*.01745329252f,f=1.8f*std::min(w,h);
  float params[]={std::cos(yaw),std::sin(yaw),std::cos(pitch),std::sin(pitch),
   f/w,f/h,2*c.panX/w,-2*c.panY/h,c.distance,c.floor,c.keyX,0,c.metal?1.f:0.f,c.shadow?1.f:0.f};
  if(c.shadow){
   D3D12_RESOURCE_BARRIER transition{};transition.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   transition.Transition={shadow_.Get(),0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_DEPTH_WRITE};
   list_->ResourceBarrier(1,&transition);
   const auto shadowDS=shadowDepth_->GetCPUDescriptorHandleForHeapStart();
   list_->ClearDepthStencilView(shadowDS,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
   list_->OMSetRenderTargets(0,nullptr,FALSE,&shadowDS);
   D3D12_VIEWPORT sv{0,0,float(shadowSize),float(shadowSize),0,1};
   D3D12_RECT sr{0,0,LONG(shadowSize),LONG(shadowSize)};
   list_->RSSetViewports(1,&sv);list_->RSSetScissorRects(1,&sr);
   list_->SetPipelineState(shadowPipeline_.Get());
   params[11]=2;
   list_->SetGraphicsRoot32BitConstants(0,14,params,0);
   list_->DrawInstanced(count_,1,0,0);
   params[11]=0;
   list_->OMSetRenderTargets(1,&rt,FALSE,&ds);
   list_->RSSetViewports(1,&vp);list_->RSSetScissorRects(1,&rect);
   std::swap(transition.Transition.StateBefore,transition.Transition.StateAfter);
   list_->ResourceBarrier(1,&transition);
   list_->SetPipelineState(pipeline_.Get());
  }
  ID3D12DescriptorHeap* heaps[]={shadowView_.Get()};
  list_->SetDescriptorHeaps(1,heaps);
  list_->SetGraphicsRootDescriptorTable(2,shadowView_->GetGPUDescriptorHandleForHeapStart());
  list_->SetGraphicsRootShaderResourceView(1,maps_->GetGPUVirtualAddress());
  list_->SetGraphicsRoot32BitConstants(0,14,params,0);
  list_->DrawInstanced(count_,1,0,0);
  if(c.shadow){
   list_->SetGraphicsRoot32BitConstant(0,0x3f800000,11);
   list_->DrawInstanced(count_,1,0,0);
  }
  D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition={color_.Get(),0,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE};
  list_->ResourceBarrier(1,&barrier);
  D3D12_TEXTURE_COPY_LOCATION dst{},src{};
  dst.pResource=readback_.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=layout_;
  src.pResource=color_.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  list_->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
  std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);list_->ResourceBarrier(1,&barrier);
  if(FAILED(list_->Close()))return false;
  ID3D12CommandList* commands[]={list_.Get()};device_.queue()->ExecuteCommandLists(1,commands);
  if(!fence_.wait_idle(device_)){failed_=true;return false;}
  void* data=nullptr;
  if(FAILED(readback_->Map(0,nullptr,&data)))return false;
  for(UINT y=0;y<h;++y)std::memcpy(rgba+y*stride,static_cast<unsigned char*>(data)+layout_.Offset+
    size_t(y)*layout_.Footprint.RowPitch,w*4);
  D3D12_RANGE none{0,0};readback_->Unmap(0,&none);
  return true;
 }
};
}
