#include <cstdint>
#include <algorithm>
#include <cstdlib>
constexpr unsigned tier(std::uint64_t ticks,unsigned cap) { return static_cast<unsigned>(std::min<std::uint64_t>(std::clamp(cap,1u,5u),1+ticks/78)); }
int main(){if(tier(0,5)!=1||tier(77,5)!=1||tier(78,5)!=2||tier(311,5)!=4||tier(312,5)!=5||tier(UINT64_MAX,5)!=5||tier(330,3)!=3) return EXIT_FAILURE;}
