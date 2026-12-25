#pragma once
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
namespace mtb::sprites {
struct Dx12SpritePipeline {
 Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
 Microsoft::WRL::ComPtr<ID3D12PipelineState> state;
 DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN; // render-target format the PSO was built for
 // Built for the HDR scene target (R16G16B16A16_FLOAT, Core/dx12_hdr_scene_frame.hpp):
 // sprite texels are sRGB-encoded 8-bit, so the pixel shader decodes them to
 // linear light and blending happens in linear light. Every other format
 // writes the texels as they are (the 8-bit and 10-bit back buffers).
 bool linear_output=false;
 static bool writes_linear(DXGI_FORMAT f){return f==DXGI_FORMAT_R16G16B16A16_FLOAT;}
 bool start(ID3D12Device* device,DXGI_FORMAT format,bool temporal=false){
  if(!device||state)return false;
  const char shader[]=R"(
Texture2D tex:register(t0); SamplerState samp:register(s0);
#ifdef MTB_MOTION
cbuffer Draw : register(b0) {float2 shift; float2 motion; float layer; float reactive;};
struct Targets {float4 color:SV_TARGET0;float depth:SV_TARGET1;float2 velocity:SV_TARGET2;float mask:SV_TARGET3;};
#endif
struct V {float2 pos:POSITION;float2 uv:TEXCOORD0;};
struct P {float4 pos:SV_POSITION;float2 uv:TEXCOORD0;};
P vs(V v){P p;p.pos=float4(v.pos,0,1);p.uv=v.uv;
#ifdef MTB_MOTION
 p.pos.xy+=shift;
#endif
 return p;}
#ifdef MTB_MOTION
Targets ps(P p){
#else
float4 ps(P p):SV_TARGET{
#endif
 float4 c=tex.Sample(samp,p.uv);
#ifdef MTB_LINEAR_OUT
 // The sRGB EOTF, piecewise (IEC 61966-2-1), as Dx12HdrSceneFrame::srgb_to_linear.
 c.rgb=lerp(pow(max((c.rgb+0.055)/1.055,0.0),2.4),c.rgb/12.92,step(c.rgb,0.04045));
#endif
#ifdef MTB_MOTION
 clip(c.a-0.0001);
 Targets t;t.color=c;t.depth=layer;t.velocity=motion;t.mask=max(reactive,c.a<0.999?1.0:0.0);return t;
#else
 return c;
#endif
}
)";
  const bool linear=writes_linear(format);
  const D3D_SHADER_MACRO linear_macros[]={{"MTB_LINEAR_OUT","1"},{nullptr,nullptr}};
  if(temporal&&!linear)return false;
  const D3D_SHADER_MACRO motion_macros[]={{"MTB_LINEAR_OUT","1"},{"MTB_MOTION","1"},{nullptr,nullptr}};
  const D3D_SHADER_MACRO* macros=temporal?motion_macros:linear?linear_macros:nullptr;
  Microsoft::WRL::ComPtr<ID3DBlob> vs,ps,blob;
  if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,macros,nullptr,"vs","vs_5_0",0,0,vs.GetAddressOf(),nullptr))||FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,macros,nullptr,"ps","ps_5_0",linear?D3DCOMPILE_IEEE_STRICTNESS:0u,0,ps.GetAddressOf(),nullptr)))return false;
  D3D12_DESCRIPTOR_RANGE range{};range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=1;
  D3D12_ROOT_PARAMETER param{};param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;param.DescriptorTable={1,&range};param.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_STATIC_SAMPLER_DESC sampler{};sampler.Filter=D3D12_FILTER_MIN_MAG_MIP_POINT;sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;sampler.MaxAnisotropy=1;sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sampler.MaxLOD=D3D12_FLOAT32_MAX;sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_PARAMETER params[2]{param,{}};
  params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[1].Constants={0,0,6};
  D3D12_ROOT_SIGNATURE_DESC rd{temporal?2u:1u,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  Dx12SpritePipeline next;
  if(FAILED(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,blob.GetAddressOf(),nullptr))||FAILED(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(next.root.GetAddressOf()))))return false;
  D3D12_INPUT_ELEMENT_DESC input[]={{"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},{"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
  D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};p.pRootSignature=next.root.Get();p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};p.InputLayout={input,2};p.SampleMask=UINT_MAX;p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;p.RasterizerState.DepthClipEnable=TRUE;
  auto& b=p.BlendState.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D12_BLEND_SRC_ALPHA;b.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;b.BlendOp=D3D12_BLEND_OP_ADD;b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.LogicOp=D3D12_LOGIC_OP_NOOP;b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
  p.DepthStencilState.DepthEnable=FALSE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;p.DepthStencilState.StencilEnable=FALSE;
  p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.NumRenderTargets=1;p.RTVFormats[0]=format;p.SampleDesc.Count=1;
  if(temporal){
   p.NumRenderTargets=4;p.BlendState.IndependentBlendEnable=TRUE;
   p.RTVFormats[1]=DXGI_FORMAT_R32_FLOAT;p.RTVFormats[2]=DXGI_FORMAT_R16G16_FLOAT;p.RTVFormats[3]=DXGI_FORMAT_R8_UNORM;
   for(UINT i=1;i<4;++i){p.BlendState.RenderTarget[i]=b;p.BlendState.RenderTarget[i].BlendEnable=FALSE;}
  }
  if(FAILED(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(next.state.GetAddressOf()))))return false;
  root=next.root;state=next.state;this->format=format;linear_output=linear;return true;
 }
};
}
