#pragma once
#include "gpu_experiment.hpp"
#include "../sprite_vertex_batch.hpp"
#include <chrono>
#include <cstring>

namespace mtb::ai::v2::gpu {

// This gate is tied to a successful presentation, not an animation tick.
// Any other draw, texture mutation, resize or window damage changes the
// viewport revision. A heartbeat also bounds the age of a retained image.
struct FrameHold {
    using Clock=std::chrono::steady_clock;
    std::uint64_t revision=0;
    Clock::time_point presented{};
    void mark(std::uint64_t current,Clock::time_point now=Clock::now()){
        revision=current;
        presented=now;
    }
    bool current(std::uint64_t serial,Clock::time_point now=Clock::now())const{
        return revision&&serial==revision&&now>=presented&&now-presented<std::chrono::milliseconds(160);
    }
};

// GPU vertex bytes plus the exact texture sequence and draw boundaries.
// A frame number, bounding box or short hash would miss valid pixel changes.
// Identical geometry can be submitted again with different texture bindings.
// Retaining the old picture additionally requires identical draw commands.
inline bool same_vertices(const sprites::VertexBatch& a,const sprites::VertexBatch& b){
    static_assert(sizeof(sprites::Vertex)==4*sizeof(float),"vertex layout changed");
    return a.vertices.size()==b.vertices.size()&&(a.vertices.empty()||
        !std::memcmp(a.vertices.data(),b.vertices.data(),a.vertices.size()*sizeof(sprites::Vertex)));
}
inline bool same_ranges(const sprites::VertexBatch& a,const sprites::VertexBatch& b){
    if(a.ranges.size()!=b.ranges.size())return false;
    for(std::size_t i=0;i<a.ranges.size();++i){
        const auto& x=a.ranges[i];
        const auto& y=b.ranges[i];
        if(x.texture_id!=y.texture_id||x.first!=y.first||x.count!=y.count)return false;
    }
    return true;
}
inline bool same_draw(const sprites::VertexBatch& a,const sprites::VertexBatch& b){
    return same_vertices(a,b)&&same_ranges(a,b);
}

// One pair per eight matching uploads in the first round, then one per 32.
// Use adjacent real frames, alternating
// order. Never make a second upload or block for a benchmark on a frame.
// Only a pair of previously verified implementations may enter this loop.
class UploadTuner {
public:
    using Clock=FrameHold::Clock;
    struct Decision {bool stream=false,sample=false;};
private:
    Race::Samples fresh_,stream_;
    Clock::time_point started_{},last_upload_{};
    std::size_t size_=0;
    unsigned pairs_=0,gap_=0;
    bool second_=false,prefer_=false,initial_=false;
    unsigned switches_=0,rounds_=0;
    LiveWindow last_{};
public:
    explicit UploadTuner(bool stream=false):prefer_(stream),initial_(stream){}
    bool streaming()const{return prefer_;}
    unsigned switches()const{return switches_;}
    unsigned rounds()const{return rounds_;}
    const LiveWindow& window()const{return last_;}
    // Discard partial comparisons during shared memory pressure. A verified
    // stream can keep drawing without the periodic fresh allocation trial.
    Decision conserve(std::size_t count,bool reusable){
        size_=count;
        second_=false;
        pairs_=0;
        gap_=6;
        return {reusable&&count!=0,false};
    }
    Decision next(std::size_t count,bool reusable,Clock::time_point now=Clock::now()){
        if(count!=size_||!reusable||!count){
            size_=count;
            pairs_=0;
            gap_=6;
            prefer_=initial_;
            second_=false;
            return {prefer_&&reusable&&count!=0,false};
        }
        // A stalled preview invalidates the whole partial comparison,
        // including complete pairs from before the pause. Preserve the
        // proven choice until a new window beats it.
        if((pairs_||second_)&&(now<last_upload_||now-last_upload_>=std::chrono::seconds(2))){
            pairs_=0;
            second_=false;
            gap_=6;
        }
        last_upload_=now;
        if(second_&&(now<started_||now-started_>std::chrono::milliseconds(250))){
            second_=false;
            gap_=6;
        }
        if(gap_){--gap_;return {prefer_,false};}
        if(!second_)started_=now;
        return {bool(pairs_%2)!=second_,true};
    }
    void completed(Decision choice,double us){
        if(!choice.sample)return;
        if(!std::isfinite(us)||us<=0){second_=false;gap_=6;return;}
        (choice.stream?stream_:fresh_).elapsed[pairs_]=us;
        if(!second_){second_=true;return;}
        second_=false;
        gap_=rounds_?30:6;
        if(++pairs_<7)return;
        last_={fresh_.median(),stream_.median(),stream_.wins(fresh_),fresh_.wins(stream_)};
        ++rounds_;
        gap_=30;
        pairs_=0;
        const auto& challenger=prefer_?fresh_:stream_;
        const auto& current=prefer_?stream_:fresh_;
        if(challenger.wins(current)>=6&&challenger.median()<0.95*current.median()){
            prefer_=!prefer_;
            ++switches_;
        }
    }
};
}
