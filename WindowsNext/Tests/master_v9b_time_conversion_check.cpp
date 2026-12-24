// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "master_v9b_primitives.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
using mtb::v9b::Clock120;
using U=std::uint64_t;
constexpr U limit=(std::numeric_limits<U>::max)();
static unsigned checks=0;
#define REQUIRE(x) do { ++checks; if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::abort();} }while(false)
int main(){
    static_assert(Clock120::deadline_nanoseconds(1).value==8333334);
    static_assert(Clock120::deadline_nanoseconds(2).value==16666667);
    static_assert(Clock120::deadline_nanoseconds(3).value==25000000);
    static_assert(Clock120::from_elapsed_nanoseconds(25000000).ticks==3);
    static_assert(Clock120::elapsed_nanoseconds({1,80}).value==8333334);
    static_assert(!Clock120::elapsed_nanoseconds({0,1}).ok);
    static_assert(!Clock120::deadline_nanoseconds(limit).ok);
    // Independent reduced fraction: 120/1e9 = 3/25e6.
    const auto test=[&](U ns){
        const auto s=Clock120::from_elapsed_nanoseconds(ns);
        const U a=(ns/25000000)*3, b=(ns%25000000)*3;
        REQUIRE(s.ticks==a+b/25000000);
        REQUIRE(s.phase==(b%25000000)*40);
        const auto back=Clock120::elapsed_nanoseconds(s);
        REQUIRE(back.ok && back.value==ns);
        const auto due=Clock120::deadline_nanoseconds(s.ticks);
        REQUIRE(due.ok && due.value<=ns);
        if(due.value) REQUIRE(Clock120::from_elapsed_nanoseconds(due.value-1).ticks<s.ticks);
        REQUIRE(Clock120::from_elapsed_nanoseconds(due.value).ticks==s.ticks);
        const auto next=Clock120::deadline_nanoseconds(s.ticks+1);
        REQUIRE(!next.ok || next.value>ns);
    };
    for(U i=0;i<1000;++i){ test(i); test(limit-i); }
    U rng=0xa12bc37d989abcdeULL;
    for(unsigned i=0;i<100000;++i){ rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; test(rng); }
    const auto last=Clock120::from_elapsed_nanoseconds(limit);
    REQUIRE(!Clock120::deadline_nanoseconds(last.ticks+1).ok);
    REQUIRE(!Clock120::elapsed_nanoseconds({last.ticks,last.phase+40}).ok);
    REQUIRE(!Clock120::elapsed_nanoseconds({limit,0}).ok);
    REQUIRE(!Clock120::elapsed_nanoseconds({0,Clock120::denominator}).ok);
    // Actual accumulator and mapping agree, including explicit dropped time.
    Clock120 clock; U accepted=0;
    for(unsigned i=0;i<100000;++i){
        rng^=rng<<13; rng^=rng>>7; rng^=rng<<17;
        const auto ns=static_cast<std::int64_t>(rng%100000001);
        const auto step=clock.advance(ns);
        REQUIRE(step.ok);
        accepted+=static_cast<U>(ns)-step.dropped_ns;
        const auto s=Clock120::from_elapsed_nanoseconds(accepted);
        REQUIRE(clock.state().ticks==s.ticks && clock.state().phase==s.phase);
        REQUIRE(Clock120::elapsed_nanoseconds(clock.state()).value==accepted);
    }
    std::printf("PASS %u checks\n",checks);
}
