// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <string_view>
namespace mtb::v9b {
// Recovered portable FNV-1a implementation, non-cryptographic only.
struct Hash128 { std::uint64_t hi, lo; constexpr bool operator==(const Hash128&) const = default; };
constexpr Hash128 fnv128(std::string_view s) noexcept {
    Hash128 h{0x6c62272e07bb0142ULL,0x62b821756295c58dULL};
    for(char c:s){
        h.lo ^= static_cast<unsigned char>(c);
        const auto a=(h.lo&0xffffffffULL)*315ULL;
        const auto b=(h.lo>>32)*315ULL+(a>>32);
        h.hi=h.hi*315ULL+(b>>32)+(h.lo<<24);
        h.lo=(b<<32)|(a&0xffffffffULL);
    }
    return h;
}
constexpr std::uint64_t fnv64(std::string_view s) noexcept {
    std::uint64_t h=14695981039346656037ULL;
    for(char c:s){h^=static_cast<unsigned char>(c);h*=1099511628211ULL;}
    return h;
}
// Exact 1/120 s tick; phase is elapsed nanoseconds multiplied by 120, modulo 1e9.
// Clamp policy inherited from the recovered prototype: at most 50 ms per call.
// Dropped elapsed time is explicit. On counter overflow the state is unchanged.
class Clock120 {
public:
    using Tick = std::chrono::duration<std::uint64_t,std::ratio<1,120>>;
    static constexpr std::uint64_t denominator=1000000000ULL;
    static constexpr std::int64_t max_frame_ns=50000000;
    struct State { std::uint64_t ticks=0, phase=0; };
    struct Advance { bool ok; unsigned steps; std::uint64_t dropped_ns; };
    struct Nanoseconds { bool ok; std::uint64_t value; };
    // Convert accepted elapsed time, not wall time lost to the frame clamp.
    // Quotient/remainder arithmetic avoids overflow from ns * 120.
    static constexpr State from_elapsed_nanoseconds(std::uint64_t ns) noexcept {
        const auto scaled=(ns%denominator)*120;
        return {(ns/denominator)*120+scaled/denominator,scaled%denominator};
    }
    // Exact inverse only for integral-nanosecond states; no silent rounding.
    static constexpr Nanoseconds elapsed_nanoseconds(State s) noexcept {
        if(s.phase>=denominator) return {false,0};
        const auto tail=(s.ticks%120)*denominator+s.phase;
        if(tail%120!=0) return {false,0};
        return join_nanoseconds(s.ticks/120,tail/120);
    }
    // First integral nanosecond at or after the requested tick boundary.
    static constexpr Nanoseconds deadline_nanoseconds(std::uint64_t tick) noexcept {
        const auto tail=(tick%120)*denominator;
        return join_nanoseconds(tick/120,(tail+119)/120);
    }
    constexpr State state() const noexcept { return state_; }
    constexpr bool restore(State s) noexcept {
        if(s.phase>=denominator) return false;
        state_=s; return true;
    }
    constexpr Advance advance(std::int64_t ns) noexcept {
        if(ns<0) return {false,0,0};
        const auto accepted=std::min(ns,max_frame_ns);
        const auto scaled=state_.phase+static_cast<std::uint64_t>(accepted)*120;
        const auto steps=scaled/denominator;
        if(steps>std::numeric_limits<std::uint64_t>::max()-state_.ticks)
            return {false,0,0};
        state_.ticks+=steps;
        state_.phase=scaled%denominator;
        return {true,static_cast<unsigned>(steps),static_cast<std::uint64_t>(ns-accepted)};
    }
private:
    static constexpr Nanoseconds join_nanoseconds(std::uint64_t seconds,
                                                   std::uint64_t tail) noexcept {
        const auto limit=(std::numeric_limits<std::uint64_t>::max)();
        if(seconds>(limit-tail)/denominator) return {false,0};
        return {true,seconds*denominator+tail};
    }
    State state_{};
};
}
