// Supply the exact pre-change header via -I<directory>, with its namespace
// renamed from mtb to baseline. See the performance note for commands.
#include "frame_history_baseline.hpp"
#include "../Source/Core/frame_history.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <utility>
#include <vector>

using Clock=std::chrono::steady_clock;

template<class History>
static std::pair<double,double> run(const std::vector<double>& frames){
    History history;
    for(std::size_t i=0;i<240;++i)history.add(frames[i]);
    double checksum=0;
    const auto start=Clock::now();
    for(std::size_t i=240;i<frames.size();++i){
        history.add(frames[i]);
        checksum+=history.percentile_ms(95)+history.percentile_ms(99);
    }
    return {std::chrono::duration<double,std::milli>(Clock::now()-start).count(),checksum};
}

static bool compare(const char* label,const std::vector<double>& frames){
    const auto old_warm=run<baseline::FrameHistory>(frames);
    const auto new_warm=run<mtb::FrameHistory>(frames);
    if(old_warm.second!=new_warm.second)return false;
    std::vector<double> before,after;
    for(unsigned i=0;i<7;++i){
        std::pair<double,double> a,b;
        if(i%2==0){
            a=run<baseline::FrameHistory>(frames);b=run<mtb::FrameHistory>(frames);
        }else{
            b=run<mtb::FrameHistory>(frames);a=run<baseline::FrameHistory>(frames);
        }
        if(a.second!=b.second)return false;
        before.push_back(a.first);after.push_back(b.first);
    }
    std::sort(before.begin(),before.end());std::sort(after.begin(),after.end());
    const double a=before[3],b=after[3];
    std::cout<<label<<": "<<a<<" -> "<<b<<" ms; "<<100*(a-b)/a
             <<"% less time; "<<a/b<<"x speedup (matched checksums)\n";
    return true;
}

int main(){
    constexpr std::size_t count=10240;
    std::vector<double> random(count),ordered(count),constant(count);
    std::uint32_t seed=0x1234abcdU;
    for(std::size_t i=0;i<count;++i){
        seed=seed*1664525U+1013904223U;
        random[i]=8.0+static_cast<double>(seed>>16U)/4096.0;
        ordered[i]=8.0+static_cast<double>(i)/4096.0;
        constant[i]=16.0;
    }
    std::cout<<std::fixed<<std::setprecision(2);
    return compare("Variable frame times",random)&&compare("Ordered frame times",ordered)&&
           compare("Constant frame times",constant)?0:1;
}
