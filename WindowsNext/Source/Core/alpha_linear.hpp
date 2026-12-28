#pragma once
#include "cpu_upscale.hpp"
#include "resample_lattice.hpp"

namespace mtb::upscale {

// At 2x, pixel centers lie exactly one quarter of a source pixel either
// side of the nearest center. Integer weights avoid floating point ties.
inline bool alpha_linear_2x(const std::vector<std::uint8_t>& src,unsigned w,unsigned h,
                            std::vector<std::uint8_t>& dst) {
    if(!w||!h||w>8192||h>8192||src.size()!=std::size_t(4)*w*h)return false;
    std::vector<std::uint8_t> out;
    if(!sample_region({w,h},{2*w,2*h},{0,0,w,h},{0,0,2*w,2*h},src,out,true))return false;
    dst.swap(out);
    return true;
}
} // namespace mtb::upscale
