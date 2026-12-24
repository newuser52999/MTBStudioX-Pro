#pragma once
#include "render_validation.hpp"
#include "enlargement_validation.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <numeric>

namespace mtb { class GpuFilters; }

namespace mtb::ai::v2::gpu {
using resize_lab::Bytes;
using resize_lab::fingerprint;
enum class Method { Original, Area, Direct, Tiled };
inline const char* name(Method m){
    switch(m){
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
        if(m==Method::Area){
            // With the common factors removed, a footprint contains at
            // most 65535 lattice cells. 255*255*65535 + half fits uint32.
            return upscale::area_supported(w,h,dw,dh)&&
                (w/std::gcd(w,dw))*(h/std::gcd(h,dh))<=65535;
        }
        return (m==Method::Direct||m==Method::Tiled)&&dw==2*w&&dh==2*h;
    }
};

struct Trial {
    Method method=Method::Original;
    unsigned panels=0,channels=0,before=0,after=0;
    bool passed=false;
    std::string manifest,reason;
};
struct Timing {
    unsigned pairs=0,tile_wins=0;
    double direct_us=0,tiled_us=0;
};
struct Study {
    bool software=false;
    std::string adapter,identity,diagnostic;
    Trial area,direct,tiled;
    Timing timing;
    Method enlargement=Method::Original;
    std::shared_ptr<const GpuFilters> filters;
};
// The entire boundary between model proposals and shader compilation.
// A model can propose a predefined layout. It cannot specify HLSL or flags.
enum class Layout { Square, Wide };
struct Proposal {
    bool tiled_first=false;
    Layout layout=Layout::Square;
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
        const auto s=candidate==Method::Area?reductions[i]:Shape{w,h,2*w,2*h};
        if(cancelled||!s.supports(candidate)){trial.reason="cancelled or invalid shape";return trial;}
        const auto input=fixture(s,i);
        const auto ref=candidate==Method::Area?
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
