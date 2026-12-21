#include "sparse_dual_grid.hpp"
#include "sparse_material_rows.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
namespace {
using namespace mtb::geometry;
using K=std::uint32_t;
using B=std::uint8_t;
using Q=DualGridQuad;
using D=DualGridStatus;
using C=DualGridCounts;
using S=MaterialRowsStatus;
using P=MaterialRowsPolicy;
std::size_t checks=0;
void check(bool passed,const char* expr,int line) {
    ++checks;
    if(!passed) {std::cerr<<"FAIL "<<line<<": "<<expr<<'\n';std::exit(1);}
}
#define CHECK(x) check((x),#x,__LINE__)
constexpr K key(unsigned x,unsigned y,unsigned z) {return (x<<20u)|(y<<10u)|z;}
constexpr Q sentinel{{123,456,789,999},DualGridAxis::Z};

void test_grid(const std::vector<K>& keys,const std::vector<B>& flags,unsigned r) {
    // Independent dense coordinate-index oracle on small grids.
    const auto n=static_cast<std::size_t>(r);
    const auto flatten=[n](const std::array<unsigned,3>& v) {
        return (static_cast<std::size_t>(v[0])*n+v[1])*n+v[2];
    };
    const auto unpack=[](K k) {
        return std::array<unsigned,3>{(k>>20u)&1023u,(k>>10u)&1023u,k&1023u};
    };
    std::vector<K> lookup(n*n*n,std::numeric_limits<K>::max());
    for(std::size_t i=0;i<keys.size();++i) lookup[flatten(unpack(keys[i]))]=static_cast<K>(i);
    std::vector<Q> expected;
    C counts{};
    for(std::size_t i=0;i<keys.size();++i) for(unsigned a=0;a<3;++a) {
        if(!(flags[i]&(1u<<a))) continue;
        ++counts.requested;
        const auto v=unpack(keys[i]);
        const unsigned b=(a+2u)%3u,c=(a+1u)%3u;
        if(v[b]+1u==r || v[c]+1u==r) {++counts.missing;continue;}
        auto p1=v,p2=v,p3=v;
        ++p1[b];++p2[b];++p2[c];++p3[c];
        const auto i1=lookup[flatten(p1)],i2=lookup[flatten(p2)],i3=lookup[flatten(p3)];
        const auto absent=std::numeric_limits<K>::max();
        if(i1==absent || i2==absent || i3==absent) {++counts.missing;continue;}
        expected.push_back({{static_cast<K>(i),i1,i2,i3},static_cast<DualGridAxis>(a)});
        ++counts.emitted;
    }
    C actual{42,43,44};
    CHECK(count_sparse_dual_quads(keys,flags,r,actual)==D::Ok);
    CHECK(actual==counts);
    CHECK(actual.requested==actual.emitted+actual.missing);
    std::vector<Q> out(expected.size()+2,sentinel);
    actual={};
    CHECK(build_sparse_dual_quads(keys,flags,r,out,actual)==D::Ok);
    CHECK(actual==counts);
    CHECK(std::equal(expected.begin(),expected.end(),out.begin()));
    CHECK(out[expected.size()]==sentinel && out.back()==sentinel);
    if(!expected.empty()) {
        const auto saved=out;
        actual={42,43,44};const C previous=actual;
        CHECK(build_sparse_dual_quads(keys,flags,r,std::span{out}.first(expected.size()-1),actual)==D::Capacity);
        CHECK(actual==previous && out==saved);
    }
}
void grid_validation() {
    const std::vector<K> keys{0,1,1024,1025};
    const std::vector<B> flags{1,0,0,0};
    std::vector<Q> out(2,sentinel);
    C result{7,8,9};const C old=result;
    const auto unchanged=out;
    CHECK(build_sparse_dual_quads(keys,flags,0,out,result)==D::InvalidShape);
    CHECK(build_sparse_dual_quads(keys,flags,1025,out,result)==D::InvalidShape);
    CHECK(build_sparse_dual_quads(keys,std::span{flags}.first(3),2,out,result)==D::InvalidShape);
    const std::vector<B> invalid{8,0,0,0};
    CHECK(build_sparse_dual_quads(keys,invalid,2,out,result)==D::InvalidFlags);
    CHECK(count_sparse_dual_quads(keys,invalid,2,result)==D::InvalidFlags);
    for(auto bad:{std::vector<K>{0,0,1024,1025},std::vector<K>{1,0,1024,1025},
                  std::vector<K>{0,1,1024,1u<<30},std::vector<K>{0,1,1024,key(2,0,0)},
                  std::vector<K>{0,1,1024,key(0,2,0)},std::vector<K>{0,1,1024,key(0,1,2)}}) {
        CHECK(build_sparse_dual_quads(bad,flags,2,out,result)==D::InvalidKeys);
        CHECK(count_sparse_dual_quads(bad,flags,2,result)==D::InvalidKeys);
    }
    CHECK(result==old && out==unchanged);
    std::vector<K> large(kSparseGridMaxVoxels+1);
    CHECK(count_sparse_dual_quads(large,{},1024,result)==D::Capacity);
    CHECK(result==old);
    std::size_t bytes=123;
    CHECK(!sparse_dual_quad_bytes(std::numeric_limits<std::size_t>::max(),bytes) && bytes==123);
    CHECK(sparse_dual_quad_bytes(3*kSparseGridMaxVoxels,bytes) &&
          bytes==3*kSparseGridMaxVoxels*sizeof(Q));
    // Byte flags legally view output object's representation; refuse before writing.
    std::array<Q,1> alias{Q{}};
    auto alias_flags=std::span<B>{reinterpret_cast<B*>(alias.data()),4};
    alias_flags[0]=1;
    std::array<B,4> copy{};
    std::copy(alias_flags.begin(),alias_flags.end(),copy.begin());
    CHECK(build_sparse_dual_quads(keys,alias_flags,2,alias,result)==D::Overlap);
    CHECK(std::equal(copy.begin(),copy.end(),alias_flags.begin()) && result==old);
    auto count_flags=std::span<B>{reinterpret_cast<B*>(&result),4};
    std::fill(count_flags.begin(),count_flags.end(),0);
    count_flags[0]=1;
    std::copy(count_flags.begin(),count_flags.end(),copy.begin());
    CHECK(count_sparse_dual_quads(keys,count_flags,2,result)==D::Overlap);
    CHECK(build_sparse_dual_quads(keys,count_flags,2,out,result)==D::Overlap);
    CHECK(std::equal(copy.begin(),copy.end(),count_flags.begin()) && out==unchanged);
    CHECK(build_sparse_dual_quads({}, {}, 1, {}, result)==D::Ok);
    CHECK(result==C{});
}
void material_validation() {
    const std::vector<K> g{0,3,5},m{0,1,3,4,5,6};
    std::vector<K> out(5,999);
    const auto original=out;
    CHECK(match_sparse_material_rows(g,m,8,P::Exact,out)==S::Extra);
    CHECK(out==original);
    CHECK(match_sparse_material_rows(g,m,8,P::AllowExtraMaterialRows,out)==S::Ok);
    const std::vector<K> expected{0,2,4,999,999};
    CHECK(out==expected);
    CHECK(match_sparse_material_rows(g,g,8,P::Exact,out)==S::Ok);
    const std::vector<K> identity{0,1,2,999,999};
    CHECK(out==identity);
    CHECK(match_sparse_material_rows(m,g,8,P::AllowExtraMaterialRows,out)==S::Capacity);
    const std::vector<K> missing{0,4,5}, duplicate{0,0,5}, unsorted{3,0,5}, bad{0,3,8};
    CHECK(match_sparse_material_rows(g,missing,8,P::AllowExtraMaterialRows,out)==S::Missing);
    CHECK(match_sparse_material_rows(g,duplicate,8,P::Exact,out)==S::InvalidKeys);
    CHECK(match_sparse_material_rows(unsorted,g,8,P::Exact,out)==S::InvalidKeys);
    CHECK(match_sparse_material_rows(g,bad,8,P::Exact,out)==S::InvalidKeys);
    CHECK(match_sparse_material_rows(g,m,0,P::Exact,out)==S::InvalidShape);
    CHECK(match_sparse_material_rows(g,m,1025,P::Exact,out)==S::InvalidShape);
    CHECK(match_sparse_material_rows(g,m,8,static_cast<P>(99),out)==S::InvalidShape);
    CHECK(match_sparse_material_rows(g,m,8,P::Exact,std::span{out}.first(2))==S::Capacity);
    CHECK(out==identity);
    auto g_alias=g,m_alias=m;
    CHECK(match_sparse_material_rows(g_alias,m,8,P::AllowExtraMaterialRows,g_alias)==S::Overlap);
    CHECK(match_sparse_material_rows(g,m_alias,8,P::AllowExtraMaterialRows,m_alias)==S::Overlap);
    CHECK(g_alias==g && m_alias==m);
    CHECK(match_sparse_material_rows({},m,8,P::Exact,{})==S::Extra);
    CHECK(match_sparse_material_rows({},m,8,P::AllowExtraMaterialRows,{})==S::Ok);
    CHECK(match_sparse_material_rows({}, {},1,P::Exact,{})==S::Ok);
    CHECK(match_sparse_material_rows(g,{},8,P::AllowExtraMaterialRows,out)==S::Missing);
    CHECK(out==identity);
}
void material_random(std::mt19937& rng) {
    for(unsigned n=0;n<500;++n) {
        std::vector<K> g,m,reference;
        for(K k=0;k<64;++k) if(rng()%2u) {
            if(rng()%3u==0) {
                g.push_back(k);reference.push_back(static_cast<K>(m.size()));
            }
            m.push_back(k);
        }
        std::vector<K> out(g.size()+1,999);
        CHECK(match_sparse_material_rows(g,m,64,P::AllowExtraMaterialRows,out)==S::Ok);
        CHECK(std::equal(reference.begin(),reference.end(),out.begin()));
        CHECK(out.back()==999);
        auto missing=m;
        if(!g.empty()) {
            missing.erase(std::find(missing.begin(),missing.end(),g[g.size()/2]));
            const auto saved=out;
            CHECK(match_sparse_material_rows(g,missing,64,P::AllowExtraMaterialRows,out)==S::Missing);
            CHECK(out==saved);
        }
    }
}
}
int main() {
    grid_validation();
    material_validation();
    std::mt19937 rng(32918u);
    // Every occupancy mask of a 2x2x2 cube, varied flags.
    for(unsigned mask=0;mask<256;++mask) {
        std::vector<K> keys;std::vector<B> flags;
        for(unsigned v=0;v<8;++v) if(mask&(1u<<v)) {
            keys.push_back(key((v>>2u)&1u,(v>>1u)&1u,v&1u));flags.push_back(7);
        }
        test_grid(keys,flags,2);
    }
    for(unsigned t=0;t<500;++t) {
        const unsigned r=1u+static_cast<unsigned>(rng()%7u);
        std::vector<K> keys;std::vector<B> flags;
        for(unsigned x=0;x<r;++x) for(unsigned y=0;y<r;++y) for(unsigned z=0;z<r;++z)
            if(rng()%3u!=0) {keys.push_back(key(x,y,z));flags.push_back(static_cast<B>(rng()%8u));}
        test_grid(keys,flags,r);
    }
    // Huge coordinate extent, only four rows: no dense allocation in production.
    const std::array<K,4> high{key(1023,1022,1022),key(1023,1022,1023),
                               key(1023,1023,1022),key(1023,1023,1023)};
    const std::array<B,4> flags{7,0,0,0};
    std::array<Q,1> actual{};C counts{};
    const C expected_counts{3,1,2};
    const Q expected_quad{{0,1,3,2},DualGridAxis::X};
    CHECK(build_sparse_dual_quads(high,flags,1024,actual,counts)==D::Ok);
    CHECK(counts==expected_counts && actual[0]==expected_quad);
    material_random(rng);
    std::cout<<"PASS "<<checks<<" checks\n";
}
