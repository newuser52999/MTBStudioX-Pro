#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string_view>

namespace mtb::ai::v2::gpu {
inline constexpr std::uint64_t mib=1024ull*1024;

// A name alone cannot opt a virtual, remote or discrete device into UMA tuning.
inline bool radeon_890m(unsigned vendor,unsigned device,bool local,bool unified,
                        std::wstring_view description){
    if(vendor!=0x1002||!device||!local||!unified)return false;
    const auto word=[](wchar_t c){
        return (c>=L'0'&&c<=L'9')||(c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z');
    };
    auto contains=[&](std::wstring_view token){
        for(std::size_t i=0;i+token.size()<=description.size();++i){
            if(i&&word(description[i-1]))continue;
            std::size_t j=0;
            for(;j<token.size();++j){
                auto c=description[i+j];
                if(c>=L'a'&&c<=L'z')c-=L'a'-L'A';
                if(c!=token[j])break;
            }
            if(j==token.size()&&(i+j==description.size()||!word(description[i+j])))return true;
        }
        return false;
    };
    return contains(L"RADEON")&&contains(L"890M");
}

// The OS and DXGI describe overlapping memory. Never add them together.
struct UmaMemory {
    std::uint64_t total=0,available=0,budget=0,usage=0;
    bool valid()const{return total&&available<=total&&budget;}
    std::uint64_t headroom()const{return budget>usage?budget-usage:0;}
    std::uint64_t host_reserve()const{
        return std::clamp<std::uint64_t>(total/16,512*mib,2048*mib);
    }
    std::uint64_t local_reserve()const{
        return std::clamp<std::uint64_t>(budget/16,128*mib,512*mib);
    }
    bool permits(std::uint64_t gpu_bytes,std::uint64_t cpu_bytes=0)const{
        if(!valid()||headroom()<local_reserve()||available<host_reserve())return false;
        const auto host=available-host_reserve();
        return gpu_bytes<=headroom()-local_reserve()&&gpu_bytes<=host&&cpu_bytes<=host-gpu_bytes;
    }
    bool can_resume()const{return permits(128*mib,384*mib);}
};

// Two default textures plus row-padded upload/readback heaps. Conservatively
// round each allocation separately, even for very narrow, tall images.
inline std::uint64_t uma_resize_bytes(unsigned w,unsigned h,unsigned dw,unsigned dh){
    if(!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384)return 0;
    const auto align=[](std::uint64_t n){return (n+65535)&~65535ull;};
    const auto pair=[&](std::uint64_t width,std::uint64_t height){
        return align(width*height*4)+align(((width*4+255)&~255ull)*height);
    };
    return pair(w,h)+pair(dw,dh)+4*mib;
}

class UmaGuard {
public:
    using Clock=std::chrono::steady_clock;
private:
    Clock::time_point next_{},retry_{};
    bool sampled_=false,conserve_=false;
    unsigned good_=0,failures_=0;
    UmaMemory last_{};
public:
    bool conserving()const{return conserve_;}
    const UmaMemory& last()const{return last_;}
    unsigned failures()const{return failures_;}
    // Sampling happens on the editor thread. Never query the driver per frame.
    template<class Read>
    bool tick(Clock::time_point now,Read read){
        using namespace std::chrono;
        if(sampled_&&now<next_)return false;
        next_=now+seconds(1);
        sampled_=true;
        last_=read();
        if(!last_.permits(0)){
            conserve_=true;
            good_=0;
        }else if(conserve_){
            if(now<retry_||!last_.can_resume())good_=0;
            else if(++good_>=4){conserve_=false;good_=0;}
        }
        return true;
    }
    // Budget and allocation failures are reversible. Back off repeated
    // incidents within a minute without blacklisting a correct shader.
    void pressure(Clock::time_point now){
        using namespace std::chrono;
        if(failures_&&now>retry_+minutes(1))failures_=0;
        failures_=std::min(5u,failures_+1);
        retry_=now+seconds(2u<<failures_);
        conserve_=true;
        good_=0;
    }
};
}
