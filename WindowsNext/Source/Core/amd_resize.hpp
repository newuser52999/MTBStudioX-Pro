#pragma once
#include "upscale_runtime.hpp"
#include "../../../integrations/math/MC1000/amd_compute.hpp"

namespace mtb::upscale {
// Try AMD first for an explicit GPU request. In Automatic keep an already
// available DX12 pipeline and avoid starting a driver for small CPU resizes.
inline bool wants_amd(const settings::UpscaleSelection& selected, bool automatic,
                      unsigned dw, unsigned dh) noexcept {
    using settings::Compute;
    if (selected.result.backend!=Backend::NativeLSR) return false;
    if (automatic)
        return selected.device==Compute::CPU && selected.result.status==Status::Ready &&
               std::uint64_t(dw)*dh>=65536;
    return selected.device==Compute::GPU &&
           (selected.result.status==Status::Ready || selected.result.status==Status::Incompatible);
}

inline bool try_amd_resize(const settings::UpscaleSelection& selected, bool automatic,
                           const math::mc1000::Pixels& src,unsigned w,unsigned h,unsigned dw,unsigned dh,
                           math::mc1000::Pixels& dst) noexcept {
    if (!wants_amd(selected,automatic,dw,dh)) return false;
    try {
        static math::mc1000::Compute amd;
        return amd.resize(src,w,h,dw,dh,dst);
    } catch (...) { return false; }
}
} // namespace mtb::upscale
