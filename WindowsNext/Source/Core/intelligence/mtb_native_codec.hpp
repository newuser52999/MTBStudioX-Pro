#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mtb::ai::native_data::codec {
using View=std::string_view;
constexpr std::size_t limit=65536;
inline void require(bool ok){
    if(!ok)throw std::runtime_error("Invalid MTB data block");
}
inline void put(std::string& out,std::size_t n,int width){
    while(width--){out.push_back(static_cast<char>(n&255));n>>=8;}
}
inline std::size_t take(View& in,int width){
    require(in.size()>=static_cast<std::size_t>(width));
    std::size_t n=0;
    for(int i=0;i<width;++i)n|=std::size_t(static_cast<unsigned char>(in[i]))<<(8*i);
    in.remove_prefix(width);
    return n;
}

// Single-segment Zstandard frames using raw and run-length blocks only.
// The 4-byte content size and one final-block bit make each object independent.
inline std::string zstd(View src){
    require(!src.empty()&&src.size()<=limit);
    std::string out="\x28\xb5\x2f\xfd\xa0";
    put(out,src.size(),4);
    auto emit=[&](std::size_t start,std::size_t end,bool run){
        if(end==start)return;
        put(out,((end-start)<<3)|(run?2:0)|(end==src.size()?1:0),3);
        out.append(src.substr(start,run?1:end-start));
    };
    std::size_t anchor=0;
    for(std::size_t i=0,j;i<src.size();i=j){
        j=i+1;
        while(j<src.size()&&src[j]==src[i])++j;
        if(j-i>=9){emit(anchor,i,false);emit(i,j,true);anchor=j;}
    }
    emit(anchor,src.size(),false);
    return out;
}
inline void extra(std::string& out,std::size_t n){
    while(n>=255){out.push_back(static_cast<char>(255));n-=255;}
    put(out,n,1);
}
// LZ4 independent block. Reserve the trailing literals required by fast decoders.
inline std::string lz4(View src){
    require(!src.empty()&&src.size()<=limit);
    std::vector<std::size_t> last(4096,src.size());
    std::string out;
    std::size_t anchor=0;
    auto literals=[&](std::size_t end,std::size_t match){
        const auto n=end-anchor;
        put(out,(std::min<std::size_t>(n,15)<<4)|std::min<std::size_t>(match,15),1);
        if(n>=15)extra(out,n-15);
        out.append(src.substr(anchor,n));
    };
    for(std::size_t i=0;i+12<=src.size();){
        auto word=src.substr(i,4);
        const auto slot=(static_cast<std::uint32_t>(take(word,4))*2654435761u)>>20;
        auto prev=last[slot];
        last[slot]=i;
        if(prev>=i||src.substr(prev,4)!=src.substr(i,4)){++i;continue;}
        std::size_t n=4;
        while(i+n+5<src.size()&&src[prev+n]==src[i+n])++n;
        literals(i,n-4);
        put(out,i-prev,2);
        if(n>=19)extra(out,n-19);
        i+=n;
        anchor=i;
    }
    literals(src.size(),0);
    return out;
}
inline std::string pack(View src){
    auto z=zstd(src),l=lz4(src);
    if(z.size()<=l.size()&&z.size()<src.size())return "Z"+z;
    if(l.size()<src.size())return "L"+l;
    return "R"+std::string(src);
}
inline std::string unpack(View in,std::size_t size){
    require(size>0&&size<=limit&&!in.empty()&&in.size()<=limit+1);
    auto tag=in.front();
    in.remove_prefix(1);
    std::string out;
    out.reserve(size);
    auto literal=[&](std::size_t n){
        require(n<=size-out.size()&&n<=in.size());
        out.append(in.substr(0,n));in.remove_prefix(n);
    };
    if(tag=='R')literal(size);
    else if(tag=='Z'){
        require(take(in,4)==0xfd2fb528u&&take(in,1)==160&&take(in,4)==size);
        for(;;){
            auto header=take(in,3),n=header>>3;
            require(n&&n<=size-out.size()&&(header&4)==0);
            if(header&2)out.append(n,static_cast<char>(take(in,1)));
            else literal(n);
            if(header&1)break;
        }
    }else if(tag=='L'){
        auto length=[&](std::size_t n){
            if(n==15)for(;;){
                const auto b=take(in,1);n+=b;require(n<=size);
                if(b!=255)break;
            }
            return n;
        };
        while(!in.empty()){
            const auto token=take(in,1);
            literal(length(token>>4));
            if(in.empty())break;
            const auto back=take(in,2),n=4+length(token&15);
            require(back&&back<=out.size()&&n<=size-out.size());
            for(std::size_t i=0;i<n;++i)out.push_back(out[out.size()-back]);
        }
    }else require(false);
    require(out.size()==size&&in.empty());
    return out;
}
} // namespace mtb::ai::native_data::codec
