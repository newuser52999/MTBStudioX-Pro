// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "master_v9b_primitives.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace mtb::v9b;
static unsigned checks=0;
#define REQUIRE(x) do { ++checks; if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::abort();} }while(false)
int main(){
    static_assert(Clock120::Tick::period::num==1 && Clock120::Tick::period::den==120);
    static_assert(fnv64("hello")==0xa430d84680aabd0bULL);
    static_assert(fnv128("hello")==Hash128{0xe3e1efd54283d94fULL,0x7081314b599d31b3ULL});
    std::string data;
    data.clear();
    REQUIRE((fnv128(data)==Hash128{0x6c62272e07bb0142ULL,0x62b821756295c58dULL})); REQUIRE(fnv64(data)==0xcbf29ce484222325ULL);
    data.clear(); for(unsigned i=0;i<1u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0xd228cb69211a8cafULL,0x78912b704e4a296aULL})); REQUIRE(fnv64(data)==0xaf63ce4c8601d4c2ULL);
    data.clear(); for(unsigned i=0;i<2u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0x08809484f1ab1be9ULL,0x5aa073305540b572ULL})); REQUIRE(fnv64(data)==0x086c2a07b51c487aULL);
    data.clear(); for(unsigned i=0;i<3u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0xa68c004b348b5822ULL,0x836dbc78e69fbf8dULL})); REQUIRE(fnv64(data)==0x6c144a18bf0fd2edULL);
    data.clear(); for(unsigned i=0;i<7u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0x6df3ae03f94ff78cULL,0x5b515ebcb1b50f85ULL})); REQUIRE(fnv64(data)==0x0a56e73fbb474e15ULL);
    data.clear(); for(unsigned i=0;i<16u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0xd5d847e5148392e3ULL,0xfdb531485e51079dULL})); REQUIRE(fnv64(data)==0x7b9ec550acb90ad5ULL);
    data.clear(); for(unsigned i=0;i<31u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0x7e6a77de5d85b7eaULL,0x0724606ee8c05b5dULL})); REQUIRE(fnv64(data)==0xa4730c0d1834560dULL);
    data.clear(); for(unsigned i=0;i<64u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0x6dfdd75dff12697dULL,0xf10baefceb1ef34dULL})); REQUIRE(fnv64(data)==0xc4bf1514a78257e5ULL);
    data.clear(); for(unsigned i=0;i<127u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0x1e9b176d1c35fdbaULL,0x1cedaf672aa7361dULL})); REQUIRE(fnv64(data)==0x41a1c0b5a1f2b90dULL);
    data.clear(); for(unsigned i=0;i<256u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0xf1005224e56b4323ULL,0x7778ccf80236758dULL})); REQUIRE(fnv64(data)==0x2f51fc70fce28725ULL);
    data.clear(); for(unsigned i=0;i<1024u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0xaf4f31e489df5cb7ULL,0x144dc4629898858dULL})); REQUIRE(fnv64(data)==0xd0444fab0883b325ULL);
    data.clear(); for(unsigned i=0;i<4096u;++i) data.push_back(static_cast<char>((i*73u+19u)%256u));
    REQUIRE((fnv128(data)==Hash128{0x90a6efa585db6e51ULL,0xfd579bf5b2a0c58dULL})); REQUIRE(fnv64(data)==0x37848100aba86325ULL);
    Clock120 c;
    REQUIRE(c.advance(8333333).steps==0);
    REQUIRE(c.advance(1).steps==1);
    REQUIRE(c.state().phase==80);
    REQUIRE(!c.advance(-1).ok && c.state().ticks==1 && c.state().phase==80);
    REQUIRE(!c.restore({0,Clock120::denominator}) && c.state().ticks==1);
    REQUIRE(c.restore({0,0}));
    auto a=c.advance(INT64_MAX);
    REQUIRE(a.ok && a.steps==6 && a.dropped_ns==static_cast<std::uint64_t>(INT64_MAX-Clock120::max_frame_ns));
    REQUIRE(c.restore({UINT64_MAX-1,0}));
    REQUIRE(!c.advance(50000000).ok && c.state().ticks==UINT64_MAX-1 && c.state().phase==0);
    REQUIRE(c.advance(8333334).steps==1 && c.state().ticks==UINT64_MAX);
    REQUIRE(!c.advance(8333334).ok && c.state().phase==80);
    REQUIRE(c.restore({0,0}));
    for(int i=0;i<1728000;++i) REQUIRE(c.advance(50000000).steps==6);
    REQUIRE(c.state().ticks==10368000 && c.state().phase==0);
    for(const unsigned hz: {40u,60u,90u,120u,144u,180u,240u}){
        REQUIRE(c.restore({0,0}));
        std::uint64_t previous=0;
        for(unsigned f=1;f<=hz*60;++f){
            const auto now=static_cast<std::uint64_t>(f)*1000000000ULL/hz;
            REQUIRE(c.advance(static_cast<std::int64_t>(now-previous)).ok);
            REQUIRE(c.state().ticks==now*120/1000000000ULL);
            REQUIRE(c.state().phase==now*120%1000000000ULL);
            previous=now;
        }
        REQUIRE(c.state().ticks==7200 && c.state().phase==0);
    }
    std::printf("PASS %u checks\n",checks);
}
