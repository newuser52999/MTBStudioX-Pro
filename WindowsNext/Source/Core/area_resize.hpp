#pragma once
#include "alpha_linear.hpp"

namespace mtb::upscale {
using RgbaBytes=std::vector<std::uint8_t>;

inline bool area_supported(unsigned w,unsigned h,unsigned dw,unsigned dh) {
    return dw && dh && w<=16384 && h<=16384 && dw<w && dh<h &&
           w<=5*dw && h<=5*dh;
}

// Map both grids onto an integer lattice. A source pixel is dw by dh
// lattice units and an output pixel w by h. Up to 16384^2 units per
// footprint, so even an opacity-weighted channel fits comfortably in u64.
inline bool area_resize(const RgbaBytes& src,unsigned w,unsigned h,unsigned dw,unsigned dh,
                        RgbaBytes& dst,bool weight_alpha) {
    if(!area_supported(w,h,dw,dh) || src.size()!=std::size_t(w)*h*4)return false;
    try {
        RgbaBytes result(std::size_t(dw)*dh*4);
        const auto round=[](std::uint64_t n,std::uint64_t d) {
            return static_cast<std::uint8_t>(d ? (n+d/2)/d : 0);
        };
        for(unsigned y=0;y<dh;++y) {
            const auto top=y*h,bottom=top+h;
            for(unsigned x=0;x<dw;++x) {
                const auto left=x*w,right=left+w;
                std::uint64_t rgb[3]{},opacity=0;
                for(unsigned j=top/dh;j*dh<bottom;++j) {
                    const auto height=std::min(bottom,(j+1)*dh)-std::max(top,j*dh);
                    for(unsigned i=left/dw;i*dw<right;++i) {
                        const auto width=std::min(right,(i+1)*dw)-std::max(left,i*dw);
                        const auto* pixel=&src[4*(j*w+i)];
                        const std::uint64_t area=width*height;
                        opacity+=area*pixel[3];
                        const auto weight=weight_alpha ? area*pixel[3] : area;
                        for(unsigned c=0;c<3;++c)rgb[c]+=weight*pixel[c];
                    }
                }
                auto* out=&result[4*(y*dw+x)];
                for(unsigned c=0;c<3;++c)out[c]=round(rgb[c],weight_alpha ? opacity : w*h);
                out[3]=round(opacity,w*h);
            }
        }
        dst.swap(result);
        return true;
    } catch(...) {return false;}
}

// Jobs capture this value at submission. A failure never exposes a partial
// result or prevents the normal device/CPU route from being attempted.
struct RenderPlan {
    bool coverage=false,alpha_linear=false;
    bool try_enlarge(const RgbaBytes& src,unsigned w,unsigned h,unsigned dw,unsigned dh,
                     RgbaBytes& dst) const {
        return alpha_linear && dw==2*w && dh==2*h && alpha_linear_2x(src,w,h,dst);
    }
    bool try_area(const RgbaBytes& src,unsigned w,unsigned h,unsigned dw,unsigned dh,
                  RgbaBytes& dst) const {
        return coverage && area_resize(src,w,h,dw,dh,dst,true);
    }
};
} // namespace mtb::upscale
