#pragma once
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <wrl/client.h>
#include <cstddef>
#include <numeric>
namespace mtb {
class Dx12ResizePipeline {
 Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
 Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
 unsigned group_width_=8;
 bool quad_=false;
public:
 bool start(ID3D12Device* device,const void* code,std::size_t size,unsigned group_width=8,bool quad=false,
            ai::v2::gpu::Fault* fault=nullptr){
  if(group_width!=8&&group_width!=16)return false;
  if(!device||!code||!size)return false;
  D3D12_DESCRIPTOR_RANGE ranges[2]{};
  ranges[0].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  ranges[1].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
  D3D12_ROOT_PARAMETER params[3]{};
  for(unsigned i=0;i<2;++i){
   ranges[i].NumDescriptors=1;
   params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
   params[i].DescriptorTable.NumDescriptorRanges=1;
   params[i].DescriptorTable.pDescriptorRanges=&ranges[i];
   params[i].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
  }
  params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  params[2].Constants.Num32BitValues=8;
  params[2].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
  D3D12_ROOT_SIGNATURE_DESC desc{};
  desc.NumParameters=3;desc.pParameters=params;
  Microsoft::WRL::ComPtr<ID3DBlob> blob,error;
  if(dx12_failed(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&error),fault))return false;
  Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
  if(dx12_failed(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),fault))return false;
  D3D12_COMPUTE_PIPELINE_STATE_DESC p{};
  p.pRootSignature=root.Get();p.CS={code,size};
  Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
  if(dx12_failed(device->CreateComputePipelineState(&p,IID_PPV_ARGS(&pipeline)),fault))return false;
  root_=root;pipeline_=pipeline;group_width_=group_width;quad_=quad;return true;
 }
 ID3D12RootSignature* root()const{return root_.Get();}
 ID3D12PipelineState* pipeline()const{return pipeline_.Get();}
 bool record(ID3D12GraphicsCommandList* list,ID3D12DescriptorHeap* heap,D3D12_GPU_DESCRIPTOR_HANDLE srv,D3D12_GPU_DESCRIPTOR_HANDLE uav,unsigned w,unsigned h,unsigned dw,unsigned dh)const{
  if(!list||!heap||!root_||!pipeline_||!srv.ptr||!uav.ptr||!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384)return false;
  auto desc=heap->GetDesc();
  if(desc.Type!=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV||!(desc.Flags&D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE))return false;
  ID3D12DescriptorHeap* heaps[]={heap};
  list->SetDescriptorHeaps(1,heaps);
  list->SetComputeRootSignature(root_.Get());
  list->SetPipelineState(pipeline_.Get());
  list->SetComputeRootDescriptorTable(0,srv);
  list->SetComputeRootDescriptorTable(1,uav);
  const auto gx=std::gcd(w,dw),gy=std::gcd(h,dh);
  const unsigned dims[]={w,h,dw,dh,dw/gx,dh/gy,w/gx,h/gy};
  list->SetComputeRoot32BitConstants(2,8,dims,0);
  if(quad_&&(dw!=2*w||dh!=2*h))return false;
  const unsigned x=quad_?w:dw,y=quad_?h:dh;
  list->Dispatch((x+group_width_-1)/group_width_,(y+7)/8,1);
  return true;
 }
 void stop(){pipeline_.Reset();root_.Reset();}
};
}
