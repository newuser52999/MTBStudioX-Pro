#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include "settings.hpp"
namespace mtb {
struct ProcessingStats {
 struct Sample {std::uint64_t count=0;double milliseconds=0,megapixels=0;double throughput()const{return milliseconds>0?1000*megapixels/milliseconds:0;}};
 std::array<Sample,4> providers{};
 bool add(settings::Compute provider,unsigned w,unsigned h,double ms){
 auto i=static_cast<unsigned>(provider);
 if(i==0||i>=providers.size()||!w||!h||!std::isfinite(ms)||ms<=0)return false;
 auto& s=providers[i];auto next=s;if(next.count>=1000000)next={};
 ++next.count;next.milliseconds+=ms;next.megapixels+=double(w)*h/1000000;
 if(!std::isfinite(next.milliseconds)||!std::isfinite(next.megapixels))return false;
 s=next;return true;
 }
};
}
