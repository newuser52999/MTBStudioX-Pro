#pragma once
#include "cpu_upscale.hpp"

namespace mtb::upscale {

// At 2x, pixel centers lie exactly one quarter of a source pixel either
// side of the nearest center. Integer weights avoid floating point ties.
inline bool alpha_linear_2x(const std::vector<std::uint8_t>& src,unsigned w,unsigned h,
                            std::vector<std::uint8_t>& dst) {
    if(!w||!h||w>8192||h>8192||src.size()!=std::size_t(4)*w*h)return false;
    try {
        std::vector<std::uint8_t> out(std::size_t(16)*w*h);
        const auto adjacent=[](unsigned p,unsigned n) {
            if(p%2)return std::min(p/2+1,n-1);
            return p ? p/2-1 : 0u;
        };
        for(unsigned y=0;y<2*h;++y)for(unsigned x=0;x<2*w;++x) {
            const unsigned i=x/2,j=y/2,u=adjacent(x,w),v=adjacent(y,h);
            unsigned sum[3]{},opacity=0;
            const auto add=[&](unsigned a,unsigned b,unsigned weight) {
                const auto* p=&src[4*(b*w+a)];
                weight*=p[3];
                opacity+=weight;
                for(unsigned c=0;c<3;++c)sum[c]+=weight*p[c];
            };
            add(i,j,9);add(i,v,3);add(u,j,3);add(u,v,1);
            auto* pixel=&out[4*(y*2*w+x)];
            for(unsigned c=0;c<3;++c)
                pixel[c]=static_cast<std::uint8_t>(opacity ? (sum[c]+opacity/2)/opacity : 0);
            pixel[3]=static_cast<std::uint8_t>((opacity+8)/16);
        }
        dst.swap(out);
        return true;
    }catch(...){return false;}
}
} // namespace mtb::upscale
