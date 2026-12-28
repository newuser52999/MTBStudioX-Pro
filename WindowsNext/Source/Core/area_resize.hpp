#pragma once
#include "alpha_linear.hpp"
#include "resample_lattice.hpp"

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
    RgbaBytes result;
    if(!sample_region({w,h},{dw,dh},{0,0,w,h},{0,0,dw,dh},src,result,weight_alpha))return false;
    dst.swap(result);
    return true;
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
