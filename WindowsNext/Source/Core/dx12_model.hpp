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
 Ptr<ID3D12PipelineState> pipeline_;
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
 float metalOverride;
};
struct InputVertex {float3 pos:POSITION; float3 rgb:COLOR; float2 mr:TEXCOORD;};
struct P {float4 pos:SV_POSITION; float3 view:TEXCOORD0; float3 rgb:COLOR; float2 mr:TEXCOORD1;};
float3 pitch(float3 p){
 return float3(p.x,rotation.z*p.y-rotation.w*p.z,rotation.w*p.y+rotation.z*p.z);
}
P vs(InputVertex v){
 float3 q=float3(rotation.x*v.pos.x+rotation.y*v.pos.z,v.pos.y,
                 rotation.x*v.pos.z-rotation.y*v.pos.x);
 // Project each triangle along the key light onto the model's support plane.
 if(frame.w>0)q-=(q.y-frame.y)*float3(frame.z,1,.48);
 P o;o.view=pitch(q)-float3(0,0,frame.x);
 float w=-o.view.z;
 o.pos=float4(o.view.xy*lens.xy+lens.zw*w,frame.w>0?w*.9999:w-.05,w);
 o.rgb=v.rgb;o.mr=v.mr;
 return o;
}
float4 ps(P p):SV_TARGET {
 if(frame.w>0)return float4(.012,.019,.039,.64);
 float3 N=normalize(cross(ddx(p.view),ddy(p.view)));
 float3 V=normalize(-p.view);
 if(dot(N,V)<0)N=-N;
 float3 L=normalize(pitch(float3(frame.z,1,.48)));
 float3 H=normalize(L+V);
 float nl=saturate(dot(N,L)),nv=saturate(dot(N,V));
 float rough=metalOverride>0?.23:clamp(p.mr.y,.08,1);
 float metal=metalOverride>0?1:saturate(p.mr.x);
 float3 base=metalOverride>0?float3(.63,.72,.84):p.rgb;
 float3 f0=lerp(float3(.04,.04,.04),base,metal);
 float3 F=f0+(1-f0)*pow(1-saturate(dot(H,V)),5);
 float a2=pow(rough,4);
 float nh=saturate(dot(N,H)),d=nh*nh*(a2-1)+1;
 float k=(rough+1)*(rough+1)/8;
 float spec=a2/max(.00001,12.56637*d*d*lerp(nl,1,k)*lerp(nv,1,k));
 float3 key=((1-F)*(1-metal)*base*.64+F*spec)*nl*float3(1.45,1.32,1.18);
 float sky=saturate(.5+.5*N.y);
 float3 ambient=base*(.14+.21*sky)*(1-.65*metal);
 float3 reflected=reflect(-V,N);
 float band=smoothstep(.12,.28+rough*.5,reflected.y);
 float3 studio=f0*(.09+band*.76+pow(1-nv,3)*.55);
 float rim=saturate(dot(N,normalize(float3(.65,.45,-.62))));
 float3 c=key+ambient+studio+rim*rim*float3(.21,.37,.58);
 return float4(pow(saturate(c/(1+c)),1/2.2),1);
}
)hlsl";

 bool compile(){
  auto* d=device_.device();
  D3D12_ROOT_PARAMETER param{};
  param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  param.Constants={0,0,13};
  D3D12_ROOT_SIGNATURE_DESC signature{};
  signature.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
  signature.NumParameters=1;signature.pParameters=&param;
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
   {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
  D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
  p.pRootSignature=root_.Get();p.InputLayout={inputs,3};
  p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
  p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;
  p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
  p.RasterizerState.DepthClipEnable=TRUE;
  p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
  p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
  p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
  p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  p.NumRenderTargets=1;p.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
  return SUCCEEDED(d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline_)));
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
  return SUCCEEDED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&dsv_)))&&compile()&&fence_.start(device_)&&
   SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator_)))&&
   SUCCEEDED(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),pipeline_.Get(),IID_PPV_ARGS(&list_)))&&
   SUCCEEDED(list_->Close());
 }
 bool upload(const std::vector<Vertex>& mesh){
  if(failed_||!list_||mesh.empty()||mesh.size()%3||mesh.size()>360000)return false;
  for(const auto& v:mesh)
   if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
  const UINT bytes=UINT(mesh.size()*sizeof(Vertex));
  Ptr<ID3D12Resource> next;
  if(!buffer(bytes,true,next))return false;
  void* data=nullptr;D3D12_RANGE none{0,0};
  if(FAILED(next->Map(0,&none,&data)))return false;
  std::memcpy(data,mesh.data(),bytes);next->Unmap(0,nullptr);
  vertices_=std::move(next);count_=UINT(mesh.size());return true;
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
   f/w,f/h,2*c.panX/w,-2*c.panY/h,c.distance,c.floor,c.keyX,0,c.metal?1.f:0.f};
  list_->SetGraphicsRoot32BitConstants(0,13,params,0);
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
