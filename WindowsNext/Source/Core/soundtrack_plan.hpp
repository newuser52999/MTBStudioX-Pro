#pragma once
#include <cstdint>

namespace mtb::media {
// Windows negotiates 16-bit PCM. The range starts at source zero because
// a trimmed timeline clip retains its source offset in the generated WAV.
struct SoundtrackPlan {
 std::uint64_t frames=0;
 unsigned padding=0;
 std::uint64_t bytes=0;
};
inline SoundtrackPlan plan_soundtrack(std::uint64_t end_ms,unsigned rate,unsigned channels,bool reserve_packet){
 if(!end_ms||end_ms>86400000||rate<8000||rate>192000||!channels||channels>2)return {};
 const auto frames=(end_ms*rate+999)/1000;
 const auto align=channels*2u;
 constexpr auto max_data=0xffffffffull-36;
 if(frames>max_data/align)return {};
 const auto padding=reserve_packet&&frames+1024<=max_data/align?1024u*align:0u;
 return {frames,padding,44+frames*align+padding};
}
}
