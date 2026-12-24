#pragma once
#include "resize_experiment.hpp"

namespace mtb::ai::v2::resize_lab {
struct RenderCheck {
    Score baseline, box, coverage;
    std::string manifest;
    bool verified=false;
};

// Independent oracle for small generated fixtures. Subdivide each source
// pixel into dw*dh identical samples, then bin those samples by destination.
// Unlike the production filter, this never calculates rectangle overlaps.
inline Bytes reference_grid(const Bytes& input,unsigned w,unsigned h,unsigned dw,unsigned dh) {
    if(!upscale::area_supported(w,h,dw,dh)||w>64||h>64||input.size()!=4*w*h)
        throw std::invalid_argument("invalid validation grid");
    std::vector<std::array<unsigned,4>> sums(dw*dh);
    for(unsigned y=0;y<h*dh;++y)for(unsigned x=0;x<w*dw;++x) {
        const auto* p=&input[4*((y/dh)*w+x/dw)];
        auto& acc=sums[(y/h)*dw+x/w];
        for(unsigned c=0;c<3;++c)acc[c]+=p[3]*p[c];
        acc[3]+=p[3];
    }
    Bytes expected;
    for(const auto& pixel:sums)for(unsigned c=0;c<4;++c) {
        const auto divisor=c==3 ? w*h : pixel[3];
        expected.push_back(static_cast<std::uint8_t>(divisor ?
            std::lround(double(pixel[c])/divisor) : 0));
    }
    return expected;
}

template<class Renderer>
inline RenderCheck check_render(Renderer render) {
    RenderCheck check;
    struct Shape { unsigned w,h,dw,dh; };
    constexpr Shape shapes[]={{2,2,1,1},{5,5,1,1},{5,3,3,2},{7,5,2,3},
        {9,8,7,2},{11,13,3,5},{13,11,5,3},{17,19,4,7},{19,17,9,4},
        {25,9,5,2},{30,23,29,22},{31,29,11,13}};
    std::mt19937 rng(673201);
    for(const auto [w,h,dw,dh]:shapes) {
        Bytes input(4*w*h),base,box,candidate,replay;
        for(std::size_t i=0;i<input.size();++i)
            input[i]=static_cast<std::uint8_t>(i%12==3 ? 0 : rng());
        const auto expected=reference_grid(input,w,h,dw,dh);
        if(!upscale::resize_rgba(input,w,h,dw,dh,base)||
           !upscale::area_resize(input,w,h,dw,dh,box,false)||
           !render(input,w,h,dw,dh,candidate)||!render(input,w,h,dw,dh,replay)||
           candidate.size()!=expected.size()||candidate!=replay)return check;
        const auto tally=[&](Score& score,const Bytes& pixels){
            for(std::size_t i=0;i<expected.size();++i){
                ++score.channels;
                if(pixels[i]!=expected[i])++score.errors;
            }
        };
        tally(check.baseline,base);
        tally(check.box,box);
        tally(check.coverage,candidate);
        check.manifest+=std::to_string(w)+"x"+std::to_string(h)+" -> "+
            std::to_string(dw)+"x"+std::to_string(dh)+" "+fingerprint(input)+" "+
            fingerprint(base)+" "+fingerprint(box)+" "+fingerprint(candidate)+"\n";
    }
    check.verified=check.coverage.channels>0 && check.coverage.errors==0 &&
        check.baseline.errors>0 && check.box.errors>0;
    return check;
}

inline RenderCheck validate_render() {
    return check_render([](const Bytes& src,unsigned w,unsigned h,unsigned dw,unsigned dh,Bytes& out){
        return upscale::RenderPlan{true}.try_area(src,w,h,dw,dh,out);
    });
}
} // namespace mtb::ai::v2::resize_lab
