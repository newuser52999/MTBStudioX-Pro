#pragma once
#include <cstdint>
namespace mtb {
inline std::uint64_t image_bytes(unsigned w,unsigned h){
 return w&&h&&w<=16384&&h<=16384?std::uint64_t(w)*h*4:0;
}
inline bool image_budget(unsigned w,unsigned h,unsigned dw,unsigned dh,std::uint64_t available,std::uint64_t retained=0){
 auto src=image_bytes(w,h),dst=image_bytes(dw,dh);
 if(!src||!dst)return false;
 // Reserve space for CPU buffers, GPU staging and aligned transfers.
 constexpr std::uint64_t reserve=256ull*1024*1024;
 if(available<reserve)return false;
 auto remaining=available-reserve;
 if(retained>remaining)return false;
 remaining-=retained;
 return remaining>=3*src+4*dst;
}
}
