#pragma once
#include "dx12_device.hpp"
#include <dxgi1_4.h>
#include <array>
namespace mtb {
class Dx12Viewport {
 Microsoft::WRL::ComPtr<IDXGISwapChain3> chain_;
 std::array<Microsoft::WRL::ComPtr<ID3D12Resource>,2> buffers_;
public:
 bool start(Dx12Device& d,HWND hwnd,UINT width,UINT height){
  if(chain_||!d.active()||!hwnd||!width||!height)return false;
  Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
  if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
  DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=width;desc.Height=height;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
  Microsoft::WRL::ComPtr<IDXGISwapChain1> chain;
  if(FAILED(factory->CreateSwapChainForHwnd(d.queue(),hwnd,&desc,nullptr,nullptr,chain.GetAddressOf())))return false;
  if(FAILED(chain.As(&chain_)))return false;
  for(UINT i=0;i<2;++i)if(FAILED(chain_->GetBuffer(i,IID_PPV_ARGS(buffers_[i].GetAddressOf())))){stop();return false;}
  return true;
 }
 // Caller must ensure GPU work has completed before releasing buffers.
 void stop(){for(auto& b:buffers_)b.Reset();chain_.Reset();}
 bool active()const{return chain_.Get()!=nullptr;}
 HRESULT present(){return chain_?chain_->Present(1,0):E_FAIL;}
};
}
