#pragma once
#include "dx12_preview_rays.hpp"
#include "dx12_temporal_upscale.hpp"
#include "dx12_hdr_scene_frame.hpp"
#include "dx12_sprite_draw.hpp"
#include "preview_motion.hpp"
namespace mtb::graphics {
// The synchronous viewport owns submission and waits. Release or replace
// this entire set only between completed frames, never from the recorder.
class TemporalPreview {
    using Heap=Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>;
    static constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    static constexpr auto pixel=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    static constexpr auto target=D3D12_RESOURCE_STATE_RENDER_TARGET;
    static constexpr auto write=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    struct Set {
        Dx12TemporalUpscaler pass;
        sprites::Dx12SpritePipeline pipeline;
        PreviewResource aux[3],resolved;
        Heap rtv,srv;
        UINT stride=0,w=0,h=0,ow=0,oh=0;
        sprites::VertexBatch previous;
        uint64_t index=0;
#ifdef MTB_PREVIEW_DXR
        PreviewRays rays;
#endif
        bool ray=false;
        bool start(Dx12Device& device, PreviewBudget* budget, PreviewTicket& history,PreviewTicket& ray_ticket,
                   UINT width,UINT height,UINT out_w,UINT out_h,bool use_rays) {

            auto* d=device.device();
            w=width;h=height;ow=out_w;oh=out_h;
            auto texture=[](UINT x,UINT y,DXGI_FORMAT fmt,D3D12_RESOURCE_FLAGS flags){
                auto r=hdr::Dx12HdrSceneFrame::target_desc(x,y);r.Format=fmt;r.Flags=flags;return r;
            };
            constexpr auto rt=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            constexpr auto uav=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            constexpr auto none=D3D12_RESOURCE_FLAG_NONE;
            const auto output=texture(ow,oh,DXGI_FORMAT_R16G16B16A16_FLOAT,uav);
            // Last four entries mirror Dx12TemporalUpscaler's two histories,
            // previous depth and previous normal. Charge committed allocation sizes.
            D3D12_RESOURCE_DESC resources[]={texture(w,h,DXGI_FORMAT_R32_FLOAT,rt),
              texture(w,h,DXGI_FORMAT_R16G16_FLOAT,rt),texture(w,h,DXGI_FORMAT_R8_UNORM,rt),
              output,output,output,texture(w,h,DXGI_FORMAT_R32_FLOAT,none),
              texture(w,h,DXGI_FORMAT_R16G16B16A16_SNORM,none)};
            if(!admit_preview(device,budget,history,"Temporal preview",resources,8))return false;
            const auto& code=preview_bytecode(use_rays);
            if(code.empty())return false;
#ifdef MTB_PREVIEW_DXR
            if(use_rays){
                if(!rays.start(device,budget,ray_ticket,6*512))return false;
                ray=true;
            }
#endif
            if(!pass.start(d,code.data(),code.size(),w,h,ow,oh,ray) ||
               !pipeline.start(d,hdr::Dx12HdrSceneFrame::kSceneFormat,true))return false;
            D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;heap.NumDescriptors=3;
            if(FAILED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtv))))return false;
            stride=d->GetDescriptorHandleIncrementSize(heap.Type);
            heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;heap.NumDescriptors=2;
            heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if(FAILED(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&srv))))return false;
            D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
            auto handle=rtv->GetCPUDescriptorHandleForHeapStart();
            for(unsigned i=0;i<3;++i) {
                if(FAILED(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,resources+i,read,nullptr,
                                                     IID_PPV_ARGS(&aux[i]))))return false;
                d->CreateRenderTargetView(aux[i].Get(),nullptr,handle);handle.ptr+=stride;
            }
            if(FAILED(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&output,pixel,nullptr,
                                                 IID_PPV_ARGS(&resolved))))return false;
            handle=srv->GetCPUDescriptorHandleForHeapStart();
            d->CreateShaderResourceView(resolved.Get(),nullptr,handle);
            handle.ptr+=d->GetDescriptorHandleIncrementSize(heap.Type);
            d->CreateShaderResourceView(resolved.Get(),nullptr,handle);
            return true;
        }
        static void change(ID3D12GraphicsCommandList* list,ID3D12Resource* r,D3D12_RESOURCE_STATES before,
                           D3D12_RESOURCE_STATES after) {
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};list->ResourceBarrier(1,&b);
        }
        bool matching(const sprites::VertexBatch& batch)const {
            if(previous.vertices.size()!=batch.vertices.size()||previous.ranges.size()!=batch.ranges.size())return false;
            for(size_t i=0;i<batch.ranges.size();++i){
                const auto& a=batch.ranges[i];const auto& b=previous.ranges[i];
                if(a.texture_id!=b.texture_id||a.first!=b.first||a.count!=b.count)return false;
            }
            return true;
        }
        bool record(ID3D12GraphicsCommandList* list,const hdr::Dx12HdrSceneFrame& scene,ID3D12Resource* back,
                    D3D12_CPU_DESCRIPTOR_HANDLE out,const hdr::OutputSettings& settings,
                    const sprites::VertexBatch& batch,const sprites::Dx12SpriteBuffer& buffer,
                    const sprites::Dx12SpriteTextures& textures,const std::vector<sprites::TextureSlot>& slots) {
            std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> handles;
            if(!sprites::sprite_handles(pipeline,buffer,batch,textures,slots,handles))return false;
            for(const auto& range:batch.ranges)if(range.count%6||range.first%6)return false;
            const bool reuse=matching(batch);
            const auto jitter=lsr::temporal::jitter_offset(index,lsr::temporal::jitter_phase_count(w,ow));
            D3D12_GPU_VIRTUAL_ADDRESS tlas=0;
#ifdef MTB_PREVIEW_DXR
            if(ray && !(tlas=rays.record(list,batch)))return false;
#endif
            auto draw=[&](ID3D12GraphicsCommandList* cmd,D3D12_CPU_DESCRIPTOR_HANDLE color) {
                D3D12_CPU_DESCRIPTOR_HANDLE targets[4]{color};
                auto handle=rtv->GetCPUDescriptorHandleForHeapStart();
                for(UINT i=0;i<3;++i) {
                    change(cmd,aux[i].Get(),read,target);
                    const float clear[4]={i==0?float(batch.vertices.size()/6+1):0.f,0,0,0};
                    cmd->ClearRenderTargetView(handle,clear,0,nullptr);
                    targets[i+1]=handle;handle.ptr+=stride;
                }
                cmd->OMSetRenderTargets(4,targets,FALSE,nullptr);
                cmd->SetGraphicsRootSignature(pipeline.root.Get());cmd->SetPipelineState(pipeline.state.Get());
                ID3D12DescriptorHeap* heaps[]={textures.heap()};cmd->SetDescriptorHeaps(1,heaps);
                cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                cmd->IASetVertexBuffers(0,1,&buffer.view);
                for(size_t i=0;i<batch.ranges.size();++i) {
                    const auto& range=batch.ranges[i];
                    cmd->SetGraphicsRootDescriptorTable(0,handles[i]);
                    for(UINT k=range.first;k<range.first+range.count;k+=6) {
                        auto m=preview_motion(batch.vertices.data()+k,reuse?previous.vertices.data()+k:nullptr,w,h);
                        const float constants[]={2*jitter.x/w,-2*jitter.y/h,m.x,m.y,float((batch.vertices.size()-k)/6),m.reactive};
                        cmd->SetGraphicsRoot32BitConstants(1,6,constants,0);
                        cmd->DrawInstanced(6,1,k,0);
                    }
                }
                cmd->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
                for(auto& r:aux)change(cmd,r.Get(),target,read);
                return true;
            };
            auto resolve=[&](const hdr::Dx12HdrEncodePass& encode) {
                change(list,scene.scene(),pixel,read);change(list,resolved.Get(),pixel,write);
                Dx12TemporalUpscaler::Frame frame{};
                frame.color=scene.scene();frame.depth=aux[0].Get();frame.motion=aux[1].Get();frame.reactive=aux[2].Get();
                frame.output=resolved.Get();frame.render_width=w;frame.render_height=h;frame.jitter=jitter;frame.reset=!reuse;
                lsr::temporal::UpscaleSettings policy{};policy.hdr=true;policy.depth_tolerance=0.f;
                if(!pass.record(list,frame,policy,tlas))return false;
                change(list,scene.scene(),read,pixel);change(list,resolved.Get(),write,pixel);
                return encode.record(list,srv.Get(),srv->GetGPUDescriptorHandleForHeapStart(),out,
                                     resolved.Get(),nullptr,back,settings);
            };
            return scene.record(list,back,out,settings,draw,true,resolve);
        }
    };
    std::unique_ptr<Set> set_;
    PreviewTicket history_,rays_;
    ULONGLONG retry_=0;
    bool attempted_rays_=false;
public:
    bool active()const{return set_ && set_->index;}
    // Borrowed until the next frame, for readback on an idle viewport.
    ID3D12Resource* resolved_after_fence()const{return active()?set_->resolved.Get():nullptr;}
    bool ray_active()const{return active()&&set_->ray;}
    void invalidate(){if(set_){set_->pass.invalidate();set_->previous={};set_->index=0;}}
    bool release(Dx12Viewport& view,PreviewBudget* budget) {
        const auto fence=view.last_signal(),done=view.completed_signal();
        if(fence!=done||done==UINT64_MAX)return false;
        set_.reset();
        if(history_&&(!budget||!budget->release_group(history_,fence,done)))return false;
        if(rays_&&(!budget||!budget->release_group(rays_,fence,done)))return false;
        return true;
    }
    bool present(Dx12Viewport& view,Dx12Device& device,const hdr::Dx12HdrSceneFrame& scene,
                 const hdr::OutputSettings& settings,const sprites::VertexBatch& batch,
                 const sprites::Dx12SpriteBuffer& buffer,const sprites::Dx12SpriteTextures& textures,
                 const std::vector<sprites::TextureSlot>& slots,PreviewBudget* budget,bool monitor,bool request_rays) {
        if(!view.frame_ready()||!view.back_buffer()||view.last_signal()!=view.completed_signal())return false;
        if(batch.vertices.empty()){invalidate();return false;}
        const auto desc=view.back_buffer()->GetDesc();
        const UINT w=scene.width(),h=scene.height(),ow=UINT(desc.Width),oh=desc.Height;
        bool ray=false;
#ifdef MTB_PREVIEW_DXR
        ray=request_rays&&batch.vertices.size()<=6*512&&PreviewRays::supported(device.device());
#endif
        if(set_&&(set_->w!=w||set_->h!=h||set_->ow!=ow||set_->oh!=oh||attempted_rays_!=ray))
            if(!release(view,budget))return false;
        if(!set_){
            if(GetTickCount64()<retry_)return false;
            attempted_rays_=ray;
            for(;;){
                set_=std::make_unique<Set>();
                if(set_->start(device,budget,history_,rays_,w,h,ow,oh,ray))break;
                if(!release(view,budget))return false;
                if(!ray){retry_=GetTickCount64()+2000;return false;}
                ray=false;
            }
        }
        const bool ok=view.clear_frame(device,monitor,[&](ID3D12GraphicsCommandList* list){
            return set_->record(list,scene,view.back_buffer(),view.back_buffer_rtv(),settings,batch,buffer,textures,slots);
        });
        if(ok){set_->previous=batch;++set_->index;}
        else {invalidate();if(view.frame_ready()){release(view,budget);retry_=GetTickCount64()+2000;}}
        return ok;
    }
};
}
