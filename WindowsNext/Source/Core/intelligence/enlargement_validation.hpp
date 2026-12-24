#pragma once
#include "resize_experiment.hpp"

namespace mtb::ai::v2::resize_lab {
struct Enlargement {
    Score baseline,candidate;
    std::string manifest;
    bool verified=false;
};

// Small independent oracle: integrate a separable tent centered on each
// source sample. Clamping the query coordinates replicates image edges.
inline Bytes tent_reference(const Bytes& src,unsigned w,unsigned h) {
    if(!w||!h||w>32||h>32||src.size()!=4*w*h)throw std::invalid_argument("invalid enlargement fixture");
    Bytes result;
    for(unsigned y=0;y<2*h;++y)for(unsigned x=0;x<2*w;++x) {
        const double sx=std::clamp((x+0.5)/2-0.5,0.,double(w-1));
        const double sy=std::clamp((y+0.5)/2-0.5,0.,double(h-1));
        double rgb[3]{},alpha=0;
        for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i) {
            const auto* p=&src[4*(j*w+i)];
            const auto a=std::max(0.,1-std::abs(i-sx))*std::max(0.,1-std::abs(j-sy))*p[3];
            alpha+=a;
            for(unsigned c=0;c<3;++c)rgb[c]+=a*p[c];
        }
        for(const auto value:rgb)
            result.push_back(static_cast<std::uint8_t>(alpha ? std::lround(value/alpha) : 0));
        result.push_back(static_cast<std::uint8_t>(std::lround(alpha)));
    }
    return result;
}

inline Enlargement validate_enlargement(upscale::RenderPlan plan={false,true}) {
    Enlargement result;
    std::mt19937 rng(52972);
    for(unsigned k=0;k<12;++k) {
        const auto w=1+k,h=1+(k+3)%8;
        Bytes src(4*w*h),base,actual,replay;
        for(std::size_t n=0;n<src.size();++n)
            src[n]=static_cast<std::uint8_t>(n%4!=3 ? rng() :
                k%4==0 ? 255 : k%4==1 ? 0 : k%4==2 ? (n/4%2)*255 : rng());
        const auto ref=tent_reference(src,w,h);
        if(!upscale::resize_rgba(src,w,h,2*w,2*h,base)||
           !plan.try_enlarge(src,w,h,2*w,2*h,actual)||!plan.try_enlarge(src,w,h,2*w,2*h,replay)||
           actual.size()!=ref.size()||actual!=replay)return result;
        for(std::size_t n=0;n<ref.size();++n){
            ++result.baseline.channels;
            ++result.candidate.channels;
            result.baseline.errors+=base[n]!=ref[n];
            result.candidate.errors+=actual[n]!=ref[n];
            if((n%4==3||k%4==0)&&actual[n]!=base[n])return result;
        }
        result.manifest+=std::to_string(w)+"x"+std::to_string(h)+" "+fingerprint(src)+" "+
            fingerprint(base)+" "+fingerprint(actual)+"\n";
    }
    result.verified=result.baseline.errors>0 && result.candidate.errors==0;
    return result;
}
} // namespace mtb::ai::v2::resize_lab
