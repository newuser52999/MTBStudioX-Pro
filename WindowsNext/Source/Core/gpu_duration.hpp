#pragma once
#include <cstdint>
#include <limits>

namespace mtb {
// Zero denotes an unavailable measurement. Subtract integer ticks before
// conversion, so long-running queues retain precision for short dispatches.
inline double gpu_duration_us(std::uint64_t start,std::uint64_t end,std::uint64_t frequency){
 const auto invalid=(std::numeric_limits<std::uint64_t>::max)();
 if(!frequency||frequency==invalid||end==invalid||end<=start)return 0;
 return static_cast<double>(end-start)*1e6/static_cast<double>(frequency);
}
}
