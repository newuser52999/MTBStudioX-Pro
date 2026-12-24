#pragma once
#include "dx12_sprite_buffer.hpp"
#include "intelligence/gpu_live.hpp"

namespace mtb::sprites {
// A single viewport owns this object. The next prepare is legal only after
// completion of the previous draw. Never replace an in-flight vertex buffer.
class LiveSprites {
    using Fault=ai::v2::gpu::Fault;
    using Tuner=ai::v2::gpu::UploadTuner;
    Dx12SpriteBuffer buffer_;
    VertexBatch previous_;
    ai::v2::gpu::FrameHold hold_;
    Tuner tuner_;
    Tuner::Decision decision_{};
    double elapsed_=0;
    bool active_=false,held_=false,failed_=false,conserve_=false;
    bool pressure_=false,reserve_=false,unchanged_=false;
    unsigned uploads_=0,reuses_=0,holds_=0,rescued_=0,redraws_=0;
public:
    const Dx12SpriteBuffer& buffer()const{return buffer_;}
    bool held()const{return held_;}
    void conserve(bool enabled){conserve_=enabled;}
    bool failed()const{return failed_;}
    bool pressure()const{return pressure_;}
    unsigned rescued()const{return rescued_;}
    unsigned uploads()const{return uploads_;}
    unsigned reuses()const{return reuses_;}
    unsigned holds()const{return holds_;}
    unsigned redraws_without_upload()const{return redraws_;}
    const Tuner& tuner()const{return tuner_;}

    void configure(bool enabled,bool prefer_stream,bool reserve=false){
        reserve_=enabled&&reserve;
        active_=enabled;
        hold_={};
        tuner_=Tuner(prefer_stream);
        previous_={};
        failed_=held_=conserve_=pressure_=unchanged_=false;
        uploads_=reuses_=holds_=rescued_=redraws_=0;
    }

    using Rewrite=bool(*)(const VertexBatch&,Dx12SpriteBuffer&,Fault*);
    using Upload=bool(*)(ID3D12Device*,const VertexBatch&,Dx12SpriteBuffer&,Fault*);
    bool prepare_after_fence(ID3D12Device* device,const VertexBatch& batch,std::uint64_t revision,
                             Rewrite rewrite=write_vertices_after_fence,Upload upload=nullptr){
        pressure_=held_=unchanged_=false;
        if(!device||batch.vertices.empty())return false;
        // Retain only a bounded amount of scene data. Large scenes keep
        // their original path without pinning a second copy of the geometry.
        const bool eligible=active_&&!failed_&&batch.vertices.size()<=live_vertices;
        if(eligible&&buffer_.resource&&ai::v2::gpu::same_vertices(previous_,batch)){
            if(hold_.current(revision)&&ai::v2::gpu::same_ranges(previous_,batch)){
                held_=true;
                ++holds_;
            }else{
                // Damage, a heartbeat or a binding change still requires a
                // draw. Use the current ranges and the completed vertex view.
                hold_={};
                unchanged_=true;
            }
            if(conserve_)tuner_.conserve(batch.vertices.size(),true);
            return true;
        }
        hold_={};
        // A successful upload can be followed by a rejected command list.
        // Never associate its new contents with the last presented geometry.
        previous_={};
        Fault fault=Fault::None;
        if(!eligible){
            decision_={};
            // An unverified, excluded or oversized batch always takes the
            // exact fresh path. Its allocation failures still matter.
            const bool ok=(upload?upload:upload_vertices)(device,batch,buffer_,&fault);
            pressure_=!ok&&fault==Fault::Allocation;
            return ok;
        }
        if(!upload)upload=reserve_?upload_reserved_vertices:upload_vertices;
        const auto count=batch.vertices.size();
        const bool reusable=buffer_.resource&&buffer_.capacity<=live_vertices*sizeof(Vertex)&&buffer_.capacity>=count*sizeof(Vertex);
        decision_=conserve_?tuner_.conserve(count,reusable):tuner_.next(count,reusable);
        const auto start=Tuner::Clock::now();
        bool ok=decision_.stream?rewrite(batch,buffer_,&fault):upload(device,batch,buffer_,&fault);
        elapsed_=std::chrono::duration<double,std::micro>(Tuner::Clock::now()-start).count();
        if(ok)return true;
        pressure_=fault==Fault::Allocation;
        if(FAILED(device->GetDeviceRemovedReason()))return false;
        if(!decision_.stream&&pressure_&&reusable){
            // A rejected fresh upload leaves the previous buffer intact.
            // Its fence has completed. Write this frame's data and discard
            // the interrupted timing pair instead of presenting old pixels.
            decision_=tuner_.conserve(count,true);
            fault=Fault::None;
            ok=rewrite(batch,buffer_,&fault);
            if(ok)++rescued_;
            else if(fault!=Fault::Allocation)failed_=true;
        }else if(decision_.stream){
            // A failed rewrite can use an independent upload on this frame.
            failed_=!pressure_;
            decision_=tuner_.conserve(count,false);
            fault=Fault::None;
            ok=upload(device,batch,buffer_,&fault);
            pressure_=pressure_||(!ok&&fault==Fault::Allocation);
        }
        return ok;
    }
    void presented(VertexBatch&& batch,std::uint64_t revision){
        if(held_||!active_||failed_||batch.vertices.size()>live_vertices)return;
        if(unchanged_){
            // No upload took place, so this cannot complete a timing pair.
            ++redraws_;
        }else{
            ++uploads_;
            if(decision_.stream)++reuses_;
            tuner_.completed(decision_,elapsed_);
        }
        previous_=std::move(batch);
        hold_.mark(revision);
    }
};
}
