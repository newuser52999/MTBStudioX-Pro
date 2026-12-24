#pragma once
#include "gpu_fault.hpp"
#include "radeon_uma.hpp"
#include "render_validation.hpp"
#include "enlargement_validation.hpp"
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <numeric>

namespace mtb { class GpuFilters; }

namespace mtb::ai::v2::gpu {
using resize_lab::Bytes;
using resize_lab::fingerprint;
enum class Method { Original, Area, Direct, Tiled, Half, Quad };
inline const char* name(Method m){
    switch(m){
    case Method::Quad:return "QuadCS";
    case Method::Half:return "HalfCS";
    case Method::Area:return "AreaCS";
    case Method::Direct:return "DirectCS";
    case Method::Tiled:return "TiledCS";
    default:return "Bilinear";
    }
}

struct Shape {
    unsigned w,h,dw,dh;
    bool supports(Method m)const{
        if(!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384)return false;
        if(m==Method::Half)return 2*dw==w&&2*dh==h;
        if(m==Method::Area){
            // With the common factors removed, a footprint contains at
            // most 65535 lattice cells. 255*255*65535 + half fits uint32.
            return upscale::area_supported(w,h,dw,dh)&&
                (w/std::gcd(w,dw))*(h/std::gcd(h,dh))<=65535;
        }
        return (m==Method::Direct||m==Method::Tiled||m==Method::Quad)&&dw==2*w&&dh==2*h;
    }
};

struct Trial {
    Method method=Method::Original;
    unsigned panels=0,channels=0,before=0,after=0;
    bool passed=false;
    std::string manifest,reason;
    Fault fault=Fault::None;
};
struct Timing {
    unsigned pairs=0,tile_wins=0;
    double direct_us=0,tiled_us=0;
};
// Only verified dispatches are eligible. All competitors see the same
// image in each round. A missing timestamp invalidates the comparison.
constexpr unsigned bit(Method m){return 1u<<static_cast<unsigned>(m);}
constexpr unsigned bucket(Shape s){return std::uint64_t(s.dw)*s.dh>131072?1:0;}
struct Race {
    struct Samples {
        Method method=Method::Original;
        std::array<double,7> elapsed{};
        bool complete()const{
            for(double t:elapsed)if(!(t>0&&std::isfinite(t)))return false;
            return true;
        }
        double median()const{
            auto sorted=elapsed;
            std::sort(sorted.begin(),sorted.end());
            return sorted[3];
        }
        unsigned wins(const Samples& base)const{
            unsigned n=0;
            for(unsigned i=0;i<elapsed.size();++i)n+=elapsed[i]<base.elapsed[i];
            return n;
        }
    };
    Shape shape{};
    std::array<Samples,3> entries{};
    Method winner=Method::Original;
    // If no optimization clears both gates keep the simplest valid kernel.
    void finish(unsigned verified){
        const Samples* best=nullptr;
        for(const auto& entry:entries){
            if(entry.method==Method::Original||!(verified&bit(entry.method)))continue;
            if(!best){best=&entry;continue;}
            if(best->complete()&&entry.complete()&&entry.wins(*best)>=6&&
               entry.median()<best->median()*0.95)best=&entry;
        }
        winner=best?best->method:Method::Original;
    }
    std::string report()const{
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<shape.dw<<"x"<<shape.dh<<" -> "<<name(winner)<<"   |   us";
        for(const auto& e:entries)if(e.method!=Method::Original){
            out<<"   "<<name(e.method)<<" ";
            if(e.complete())out<<e.median();else out<<"n/a";
        }
        return out.str();
    }
};
struct ReuseCheck {
    Race::Samples fresh,retained;
    bool failed=false,invalid_fresh=false;
    unsigned hits=0;
    bool allocation_failed=false,setup_failed=false;
    bool complete()const{return !failed&&!setup_failed&&!allocation_failed&&hits==7&&fresh.complete()&&retained.complete();}
    bool faster()const{
        return complete()&&retained.wins(fresh)>=6&&retained.median()<fresh.median()*0.95;
    }
    std::string report()const{
        if(failed)return "reuse failed verification";
        if(!complete())return "reuse unavailable";
        std::ostringstream text;
        text.imbue(std::locale::classic());
        text<<"full job us   fresh "<<fresh.median()<<"   reuse "<<retained.median()
            <<"   wins "<<retained.wins(fresh)<<"/7   "<<(faster()?"reuse":"fresh");
        return text.str();
    }
};
// CPU preparation time only. A separate GPU copy and readback validates
// each changing vertex buffer before any timing can grant eligibility.
// A mapped write can finish within one Windows performance-counter tick.
// Bound the operation by the first distinct reading. Never repeat a write,
// invent a duration, or wait indefinitely for a stalled clock.
template<class Clock>
inline double upload_elapsed_us(typename Clock::time_point start){
    for(unsigned i=0;i<8;++i){
        const auto end=Clock::now();
        if(end!=start)return std::chrono::duration<double,std::micro>(end-start).count();
    }
    return 0;
}

struct VertexTrial {
    Race::Samples fresh,stream;
    unsigned verified=0;
    bool failed=false,allocation_failed=false,reserve=false;
    bool complete()const{return !failed&&!allocation_failed&&verified==16&&fresh.complete()&&stream.complete();}
    bool faster()const{
        return complete()&&stream.wins(fresh)>=6&&stream.median()<0.95*fresh.median();
    }
    std::string report()const{
        if(failed)return "Live preview: vertex streaming failed verification.";
        if(!complete())return "Live preview: standard uploads.";
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s<<"Live preview CPU upload us   fresh "<<fresh.median()<<"   stream "<<stream.median()
         <<"   wins "<<stream.wins(fresh)<<"/7   "<<(faster()?"stream":"fresh")
         <<"   GPU checks "<<verified<<(reserve?"   64-sprite capacity":"   exact capacity");
        return s.str();
    }
};
// A window contains only aggregate preparation costs. Never copy frame
// contents, texture identifiers, application paths or project sizes to disk.
struct LiveWindow {
    double fresh_us=0,stream_us=0;
    unsigned stream_wins=0,fresh_wins=0;
    bool valid()const{
        return fresh_us>0&&stream_us>0&&std::isfinite(fresh_us)&&std::isfinite(stream_us)&&
               std::isfinite(stream_us/fresh_us)&&stream_us/fresh_us>0&&
               fresh_wins<=7&&stream_wins<=7&&fresh_wins+stream_wins<=7;
    }
    const char* preference()const{
        if(valid()&&stream_wins>=6&&stream_us<0.95*fresh_us)return "Stream";
        if(valid()&&fresh_wins>=6&&fresh_us<0.95*stream_us)return "Fresh";
        return "Inconclusive";
    }
    std::string report()const{
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<"Live upload window: Fresh "<<fresh_us<<" us, Stream "<<stream_us
           <<" us. Stream wins "<<stream_wins<<"/7, Fresh wins "<<fresh_wins<<"/7. "<<preference();
        return out.str();
    }
};
struct Study {
    VertexTrial vertices;
    bool software=false,device_lost=false,memory_deferred=false;
    std::string adapter,identity,diagnostic;
    Trial area,direct,tiled,half,quad;
    std::array<Race,4> races{};
    std::array<ReuseCheck,4> reuse{};
    unsigned skipped=0;
    Timing timing;
    Method enlargement=Method::Original;
    std::shared_ptr<const GpuFilters> filters;
    bool uma_guarded=false,allocation_failed=false,setup_failed=false;
    void interrupt(Fault reason,bool active){
        device_lost=!active;
        setup_failed=active&&reason==Fault::Setup;
        memory_deferred=active&&!setup_failed;
        allocation_failed=active&&reason==Fault::Allocation;
        filters.reset();
        timing={};
        races={};
        enlargement=Method::Original;
        if(!active)diagnostic+="Adapter unavailable. ";
        else if(setup_failed)diagnostic+="DX12 resource setup unavailable. Check device support and Retest. ";
        else if(allocation_failed)diagnostic+="GPU study stopped after an allocation failure. ";
    }
    bool admit_uma(const UmaMemory& memory,bool active){
        uma_guarded=true;
        if(device_lost||setup_failed||memory_deferred)return false;
        if(active&&memory.can_resume())return true;
        interrupt(Fault::Budget,active);
        if(active)diagnostic+=memory.valid()?"Radeon 890M GPU study deferred for memory headroom. ":
                           "Radeon 890M GPU study deferred without memory telemetry. ";
        return false;
    }
};
// The entire boundary between model proposals and shader compilation.
// A model can propose a predefined layout. It cannot specify HLSL or flags.
enum class Layout { Square, Wide };
struct Proposal {
    bool tiled_first=false;
    Layout layout=Layout::Square;
    unsigned blocked=0;
    bool skip_reuse=false;
    bool stream_first=false,skip_stream=false;
    PressureHistory pressure{}; // From local telemetry only, never model output.
    unsigned width()const{return layout==Layout::Wide?16:8;}
};
using Evaluate=std::function<Study(Proposal,const std::atomic<bool>&)>;

// A proposal controls test order only. Prefer the simpler implementation
// unless tiled dispatch wins both the paired and the median comparison.
inline Method choose(const Study& s){
    if(!s.direct.passed)return s.tiled.passed ? Method::Tiled : Method::Original;
    const auto& t=s.timing;
    if(s.tiled.passed&&t.pairs==7&&t.tile_wins>=6&&t.tile_wins<=7&&
       std::isfinite(t.direct_us)&&std::isfinite(t.tiled_us)&&
       t.tiled_us>0&&t.tiled_us<t.direct_us*0.95)return Method::Tiled;
    return Method::Direct;
}

inline Bytes fixture(Shape s,unsigned index){
    Bytes input(4*s.w*s.h);
    std::mt19937 rng(93017+index);
    for(std::size_t i=0;i<input.size();++i){
        unsigned value=rng()&255;
        if(i%4==3){
            if(index%4==0)value=255;
            if(index%4==1)value=0;
            if(index%4==2)value=((i/4)%2)*255;
        }
        input[i]=static_cast<std::uint8_t>(value);
    }
    return input;
}

// The oracle does not depend on D3D, the chosen shader or the model.
// Odd edges, partial groups, hidden RGB, non-square ratios and 1px axes.
template<class Dispatch>
Trial validate(Method candidate,Dispatch dispatch,const std::atomic<bool>& cancelled){
    Trial trial;
    trial.method=candidate;
    constexpr Shape reductions[]={{2,2,1,1},{5,5,1,1},{5,3,3,2},{7,5,2,3},
        {9,8,7,2},{11,13,3,5},{13,11,5,3},{17,19,4,7},{19,17,9,4},
        {25,9,5,2},{30,23,29,22},{31,29,11,13}};
    for(unsigned i=0;i<std::size(reductions);++i){
        const unsigned w=1+2*i,h=1+(i*5+3)%16;
        const auto s=candidate==Method::Area?reductions[i]:
            candidate==Method::Half?Shape{2*w,2*h,w,h}:Shape{w,h,2*w,2*h};
        if(cancelled||!s.supports(candidate)){trial.reason="cancelled or invalid shape";return trial;}
        const auto input=fixture(s,i);
        const auto ref=(candidate==Method::Area||candidate==Method::Half)?
            resize_lab::reference_grid(input,s.w,s.h,s.dw,s.dh):
            resize_lab::tent_reference(input,s.w,s.h);
        Bytes base,out,again;
        if(!dispatch(Method::Original,s,input,base)||cancelled||!dispatch(candidate,s,input,out)||
           cancelled||!dispatch(candidate,s,input,again)||cancelled||
           base.size()!=ref.size()||out.size()!=ref.size()){
            trial.reason="dispatch, readback or shape failure";return trial;
        }
        if(out!=again){trial.reason="non-repeatable output";return trial;}
        for(std::size_t j=0;j<ref.size();++j){
            trial.before+=base[j]!=ref[j];
            trial.after+=out[j]!=ref[j];
            ++trial.channels;
        }
        ++trial.panels;
        trial.manifest+=std::to_string(s.w)+"x"+std::to_string(s.h)+"->"+std::to_string(s.dw)+
            "x"+std::to_string(s.dh)+" "+fingerprint(input)+" "+fingerprint(base)+" "+
            fingerprint(out)+"\n";
    }
    trial.passed=trial.panels==12&&trial.channels>0&&trial.before>0&&!trial.after&&!cancelled;
    if(!trial.passed)trial.reason=trial.after?"reference mismatch":"no measured improvement";
    return trial;
}

inline std::string summary(const Trial& t){
    const auto label=std::string(name(t.method))+" ";
    if(!t.passed)return label+"rejected ("+t.reason+")";
    return label+std::to_string(t.before)+" to "+std::to_string(t.after)+
        " errors / "+std::to_string(t.channels)+" channels";
}
} // namespace mtb::ai::v2::gpu
