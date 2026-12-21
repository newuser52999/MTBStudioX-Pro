#include "sparse_attribute_delta.hpp"
#include "generation.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

namespace {
using namespace mtb::geometry;
std::size_t checks = 0;
void check(bool pass, const char* expr, int line) {
    ++checks;
    if (!pass) {
        std::cerr << "FAIL line " << line << ": " << expr << '\n';
        std::exit(1);
    }
}
#define CHECK(expr) check((expr), #expr, __LINE__)
constexpr std::uint32_t packed(unsigned x, unsigned y, unsigned z) {
    return (x<<20u)|(y<<10u)|z;
}
using B = std::uint8_t;
using K = std::uint32_t;
using S = SparseDeltaStatus;
using M = SparseDeltaMode;

// Independent small-grid oracle: direct dense position lookup and priority
// selection, with original attributes untouched during encode.
std::vector<B> oracle(const std::vector<K>& keys, unsigned resolution,
                      std::size_t channels, const std::vector<B>& raw) {
    const auto side = static_cast<std::size_t>(resolution);
    const auto offset = [side](unsigned x, unsigned y, unsigned z) {
        return (static_cast<std::size_t>(z)*side+y)*side+x;
    };
    std::vector<std::size_t> dense(side*side*side, keys.size());
    for (std::size_t i=0; i<keys.size(); ++i)
        dense[offset((keys[i]>>20)&1023u,(keys[i]>>10)&1023u,keys[i]&1023u)] = i;
    std::vector<B> out(raw);
    constexpr std::array<std::array<unsigned,3>,7> shifts{{
        {1,0,0},{0,1,0},{0,0,1},{1,1,0},{1,0,1},{0,1,1},{1,1,1}}};
    for (std::size_t i=0; i<keys.size(); ++i) {
        const auto x = (keys[i]>>20)&1023u, y = (keys[i]>>10)&1023u, z = keys[i]&1023u;
        auto p = keys.size();
        for (auto d : shifts) {
            if (x<d[0] || y<d[1] || z<d[2]) continue;
            const auto v = dense[offset(x-d[0],y-d[1],z-d[2])];
            if(v != keys.size()) p=v;
        }
        if(p != keys.size()) for(std::size_t c=0;c<channels;++c)
            out[i*channels+c]=static_cast<B>(int(raw[i*channels+c])-int(raw[p*channels+c]));
    }
    return out;
}
void roundtrip(const std::vector<K>& keys, unsigned res, std::size_t channels,
               const std::vector<B>& raw, const std::vector<B>& expected) {
    std::vector<B> encoded(raw.size()+2, 0xCC);
    CHECK(sparse_attribute_delta(keys,res,channels,raw,encoded,M::Encode)==S::Ok);
    CHECK(std::equal(expected.begin(),expected.end(),encoded.begin()));
    CHECK(encoded[raw.size()]==0xCC && encoded[raw.size()+1]==0xCC);
    encoded.resize(raw.size());
    std::vector<B> decoded(raw.size());
    CHECK(sparse_attribute_delta(keys,res,channels,encoded,decoded,M::Decode)==S::Ok);
    CHECK(decoded==raw);
    auto inplace=raw;
    CHECK(sparse_attribute_delta(keys,res,channels,inplace,inplace,M::Encode)==S::Ok);
    CHECK(inplace==expected);
    CHECK(sparse_attribute_delta(keys,res,channels,inplace,inplace,M::Decode)==S::Ok);
    CHECK(inplace==raw);
}
void validation() {
    std::size_t bytes=222;
    CHECK(!sparse_attribute_bytes(kSparseAttributeMaxVoxels+1,1,bytes));
    CHECK(!sparse_attribute_bytes(std::numeric_limits<std::size_t>::max(),16,bytes));
    CHECK(!sparse_attribute_bytes(1,0,bytes));
    CHECK(!sparse_attribute_bytes(1,17,bytes));
    CHECK(bytes==222);
    CHECK(sparse_attribute_bytes(kSparseAttributeMaxVoxels,16,bytes) && bytes==16777216u);
    CHECK(sparse_attribute_bytes(0,1,bytes) && bytes==0);
    const std::vector<K> keys{0,1};
    const std::vector<B> raw{1,2,3,4};
    std::vector<B> output{0xAA,0xAA,0xAA,0xAA};
    const auto unchanged=output;
    for (auto mode : {M::Encode,M::Decode}) {
        CHECK(sparse_attribute_delta(keys,0,2,raw,output,mode)==S::InvalidShape);
        CHECK(sparse_attribute_delta(keys,1025,2,raw,output,mode)==S::InvalidShape);
        CHECK(sparse_attribute_delta(keys,2,0,raw,output,mode)==S::InvalidShape);
        CHECK(sparse_attribute_delta(keys,2,17,raw,output,mode)==S::InvalidShape);
        CHECK(sparse_attribute_delta(keys,2,2,std::span{raw}.first(3),output,mode)==S::Capacity);
        CHECK(sparse_attribute_delta(keys,2,2,raw,std::span{output}.first(3),mode)==S::Capacity);
        CHECK(sparse_attribute_delta(keys,2,1,raw,output,mode)==S::Capacity);
        for(auto bad: {std::vector<K>{1,0},std::vector<K>{1,1},
                        std::vector<K>{0,1u<<30},std::vector<K>{0,packed(2,0,0)},
                        std::vector<K>{0,packed(0,2,0)},std::vector<K>{0,packed(0,0,2)}})
            CHECK(sparse_attribute_delta(bad,2,2,raw,output,mode)==S::InvalidKeys);
        CHECK(output==unchanged);
        std::vector<B> alias{1,2,3,4,5};
        auto alias_copy=alias;
        CHECK(sparse_attribute_delta(keys,2,2,std::span{alias}.first(4),std::span{alias}.subspan(1),mode)==S::Overlap);
        CHECK(sparse_attribute_delta(keys,2,2,std::span{alias}.subspan(1),std::span{alias}.first(4),mode)==S::Overlap);
        CHECK(alias==alias_copy);
        std::array<K,2> mutable_keys{0,1};
        const auto key_copy=mutable_keys;
        auto key_bytes=std::span<B>{reinterpret_cast<B*>(mutable_keys.data()),sizeof(mutable_keys)};
        CHECK(sparse_attribute_delta(mutable_keys,2,2,raw,key_bytes,mode)==S::Overlap);
        CHECK(mutable_keys==key_copy);
        CHECK(sparse_attribute_delta({},2,1,{},{},mode)==S::Ok);
    }
    CHECK(sparse_attribute_delta(keys,2,2,raw,output,static_cast<M>(99))==S::InvalidShape);
    CHECK(output==unchanged);
    std::vector<K> oversize(kSparseAttributeMaxVoxels+1);
    CHECK(sparse_attribute_delta(oversize,1024,1,{},{},M::Encode)==S::Capacity);
}
void registry() {
    const auto caps=catalogue();
    CHECK(caps.size()==13);
    CHECK(static_cast<int>(Provider::Magic123)==6);
    CHECK(static_cast<int>(Provider::Trellis2)==7);
    CHECK(static_cast<int>(Provider::Hunyuan3D21)==8);
    for(auto id:{Provider::Trellis2,Provider::Hunyuan3D21}) {
        for(auto task:{Task::ImageToMesh,Task::MeshTexture}) {
            CHECK(std::count_if(caps.begin(),caps.end(),[&](const auto& a){
                return a.id==id && a.task==task && a.license==License::Unknown &&
                    !a.installed && !a.ready && !a.cpu && !a.gpu;
            })==1);
            for(bool gpu:{false,true}) for(bool commercial:{false,true}) for(bool approved:{false,true}) {
                Request request{id,task,false,commercial,approved,gpu};
                CHECK(choose(caps,request)==Status::Disabled);
                request.enabled=true;
                CHECK(choose(caps,request)==Status::LicenseDenied);
                unsigned calls=0;
                const auto result=dispatch(caps,{request,Studio::CloneFusion,"input"},
                    [&](const Job&){++calls;return "unexpected";});
                CHECK(result.status==JobStatus::Rejected && result.staged_asset_id.empty() && calls==0);
            }
        }
    }
}
}
int main() {
    validation();
    registry();
    // Sparse high-resolution case tests no dense-grid allocation.
    roundtrip({0,packed(0,0,1),packed(1023,1023,1022),packed(1023,1023,1023)},
               1024,1,{250,3,1,255},{250,9,1,254});
    // Fully occupied 2^3 cube tests exact precedence (xyz diagonal wins).
    std::vector<K> cube;
    for(unsigned x=0;x<2;++x) for(unsigned y=0;y<2;++y) for(unsigned z=0;z<2;++z)
        cube.push_back(packed(x,y,z));
    const std::vector<B> raw{100,20,33,210,44,8,17,1};
    const auto expected=oracle(cube,2,1,raw);
    CHECK(expected.back()==157);
    roundtrip(cube,2,1,raw,expected);
    // Each possible neighborhood mask, including missing all predecessors.
    for(unsigned bits=0;bits<128;++bits) {
        std::vector<K> keys;
        for(unsigned i=0;i<7;++i) if((bits>>i)&1u) keys.push_back(cube[i]);
        keys.push_back(cube[7]);
        std::vector<B> values(keys.size());
        for(std::size_t i=0;i<keys.size();++i) values[i]=static_cast<B>(i*29u+bits);
        roundtrip(keys,2,1,values,oracle(keys,2,1,values));
    }
    std::mt19937 rng(1421u);
    for(unsigned iteration=0;iteration<300;++iteration) {
        const unsigned side=1u+static_cast<unsigned>(rng()%8u);
        const std::size_t channels=1u+static_cast<std::size_t>(rng()%16u);
        std::vector<K> keys;
        for(unsigned x=0;x<side;++x) for(unsigned y=0;y<side;++y) for(unsigned z=0;z<side;++z)
            if(rng()%3u!=0) keys.push_back(packed(x,y,z));
        std::vector<B> values(keys.size()*channels);
        for(auto& v:values) v=static_cast<B>(rng()%256u);
        roundtrip(keys,side,channels,values,oracle(keys,side,channels,values));
    }
    std::cout << "PASS " << checks << " checks\n";
}
