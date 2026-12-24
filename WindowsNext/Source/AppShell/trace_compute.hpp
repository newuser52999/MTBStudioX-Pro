#pragma once
#include "trace_scene.hpp"
#include "trace_shader.hpp"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>
#include <cstdio>

namespace mtb::trace {
// Portable Shader Model 5 traversal. Uses ordinary compute units, no DXR
// requirement. WARP is explicitly requested only by the Windows regression.
class Compute {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device;
    Ptr<ID3D11DeviceContext> context;
    Ptr<ID3D11ComputeShader> shader;
    Ptr<ID3D11Buffer> constants,output,readback;
    Ptr<ID3D11UnorderedAccessView> view;
    struct Input {
        Ptr<ID3D11Buffer> data;
        Ptr<ID3D11ShaderResourceView> resource;
        uint bytes=0;
    } triangles,tree,environment;
    uint outputSize=0;
    template<class T> bool upload(Input& slot,const T* ptr,uint count){
        if(!count || count>0x7fffffffu/sizeof(T))return false;
        const uint bytes=uint(sizeof(T))*count;
        if(slot.bytes<bytes){
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=bytes;
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            desc.StructureByteStride=sizeof(T);
            Input temp;
            if(FAILED(device->CreateBuffer(&desc,nullptr,&temp.data)) ||
               FAILED(device->CreateShaderResourceView(temp.data.Get(),nullptr,&temp.resource)))return false;
            temp.bytes=bytes;
            slot=std::move(temp);
        }
        const D3D11_BOX region{0,0,0,bytes,1,1};
        context->UpdateSubresource(slot.data.Get(),0,&region,ptr,0,0);
        return true;
    }
    bool resize(uint bytes){
        if(outputSize==bytes)return true;
        outputSize=0;
        view.Reset();output.Reset();readback.Reset();
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=bytes;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride=sizeof(uint);
        if(FAILED(device->CreateBuffer(&desc,nullptr,&output))||
           FAILED(device->CreateUnorderedAccessView(output.Get(),nullptr,&view)))return false;
        desc.Usage=D3D11_USAGE_STAGING;
        desc.BindFlags=0;desc.MiscFlags=0;desc.StructureByteStride=0;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateBuffer(&desc,nullptr,&readback)))return false;
        outputSize=bytes;
        return true;
    }
public:
    bool open(bool software=false){
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        if(FAILED(D3D11CreateDevice(nullptr,software?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE,
            nullptr,0,&level,1,D3D11_SDK_VERSION,&device,nullptr,&context)))return false;
        if(!software){
            Ptr<IDXGIDevice> dxgi;
            Ptr<IDXGIAdapter> adapter;
            DXGI_ADAPTER_DESC desc{};
            if(FAILED(device.As(&dxgi))||FAILED(dxgi->GetAdapter(&adapter))||
               FAILED(adapter->GetDesc(&desc))||desc.VendorId==0x1414)return false;
        }
        Ptr<ID3DBlob> code,error;
        if(FAILED(D3DCompile(computeSource,sizeof(computeSource)-1,"MTB trace",nullptr,nullptr,
                            "main","cs_5_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error))){
            if(error){
                OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
                if(software)std::fputs(static_cast<const char*>(error->GetBufferPointer()),stderr);
            }
            return false;
        }
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=sizeof(Camera);desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(device->CreateBuffer(&desc,nullptr,&constants)) &&
            SUCCEEDED(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader));
    }
    bool run(const Scene& scene,const std::vector<uint>& sky,std::vector<uint>& pixels){
        const Camera& c=scene.camera;
        if(!shader||!c.width||!c.height||c.width>3840||c.height>2160||
           std::size_t(c.skyWidth)*c.skyHeight>sky.size())return false;
        const uint count=c.width*c.height;
        const uint black=0;
        if(!resize(count*4) || !upload(triangles,scene.faces.data(),uint(scene.faces.size())) ||
           !upload(tree,scene.nodes.data(),uint(scene.nodes.size())) ||
           !upload(environment,sky.empty()?&black:sky.data(),sky.empty()?1u:uint(sky.size())))return false;
        pixels.resize(count);
        context->UpdateSubresource(constants.Get(),0,nullptr,&c,0,0);
        ID3D11ShaderResourceView* inputs[]={triangles.resource.Get(),tree.resource.Get(),environment.resource.Get()};
        context->CSSetShaderResources(0,3,inputs);
        context->CSSetConstantBuffers(0,1,constants.GetAddressOf());
        context->CSSetUnorderedAccessViews(0,1,view.GetAddressOf(),nullptr);
        context->CSSetShader(shader.Get(),nullptr,0);
        context->Dispatch((c.width+7)/8,(c.height+7)/8,1);
        context->ClearState();
        context->CopyResource(readback.Get(),output.Get());
        D3D11_MAPPED_SUBRESOURCE data{};
        if(FAILED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&data)))return false;
        std::memcpy(pixels.data(),data.pData,outputSize);
        context->Unmap(readback.Get(),0);
        return true;
    }
};
}
